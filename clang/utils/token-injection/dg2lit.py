#!/usr/bin/env python3
"""dg2lit.py: convert our GCC DejaGnu tests (g++.dg/token-injection, g++.dg/decorators,
g++.dg/token-reflections, g++.dg/modules/tokseq-*) into Clang lit tests.

Usage:
  dg2lit.py --src /opt/p3294/gcc/gcc/testsuite/g++.dg --dst OUT --report REPORT.md

Output: OUT/clang/test/TokenInjection/gcc/<token-injection|decorators|token-reflections|modules>/<name>.cpp,
auxiliary files (dg-additional-sources, sibling headers) in .../<dir>/Inputs/.
The script is idempotent: it rewrites every output file and removes earlier outputs of
its own (files carrying the "by dg2lit.py" marker) that it no longer produces.

Mapping (see the report for details):
  dg-do compile           -> RUN: %clang_cc1 -std=c++26 <flags> -fsyntax-only -verify %s
                             or, if the test includes a standard header (<meta> too):
                             REQUIRES: cxx-stdlib; RUN: %clang %{cxx-stdlib} -std=c++26 <flags>
                             -fsyntax-only -Xclang -verify %s (the library lit.cfg.py finds)
  dg-do run               -> REQUIRES: cxx-stdlib-run; RUN: %clangxx %{cxx-stdlib-run} ... -o %t;
                             RUN: %t [| FileCheck %s] (compiled, linked and run with that library;
                             module tests: every step through the driver, interfaces with --precompile)
  dg-error/warning/message-> expected-error/warning/note[-re][@+N|@-N|@*:*] {{...}}
  dg-output               -> CHECK:/CHECK-NEXT:/CHECK-EMPTY: lines appended at the end of the file
  dg-bogus                -> dropped (the default under -verify)
  dg-prune-output         -> dropped (notes: covered by -verify-ignore-unexpected=note or caveat)
  dg-excess-errors        -> -verify-ignore-unexpected=error (caveat)
  dg-skip-if *-*-*        -> REQUIRES: token-injection-<tag> or UNSUPPORTED: true
  dg-final scan-*, dg-*-multiline-output -> DG2LIT-MANUAL
"""

import argparse
import collections
import json
import os
import re
import shutil
import sys

MARKER = 'by dg2lit.py'
SUBDIRS = ['token-injection', 'decorators', 'token-reflections']
# our modules tests (modules/token-* are GCC upstream's); .H parts are header units
MODULES_GLOB = re.compile(r'^tokseq-.*\.[CH]$')

# ---------------------------------------------------------------- options

# GCC option -> implied options (gcc/c-family/c.opt of the fork)
IMPLIES = {
    '-ftoken-injection': ['-freflection'],
    '-fproc-macro': ['-ftoken-injection'],
    '-fmetaclass': ['-ftoken-injection'],
    '-ftoken-reflections': ['-ftoken-injection'],
    '-fnative-call': ['-ftoken-injection'],
    '-fnative-macro-lib=': ['-fnative-call'],
    '-fnative-macro-path=': ['-fnative-call'],
    '-fsplice-ctor-dtor': ['-freflection'],
}
# Options kept with the same spelling (Clang defines them with these spellings).
KEEP_PREFIXES = ['-fproc-macro', '-fmetaclass', '-ftoken-reflections', '-fdecorator-eager-instantiation',
                 '-fmacro-lookup=', '-fnative-call', '-fnative-macro-lib=', '-fnative-macro-path=', '-fsplice-ctor-dtor']
KEEP_WARNINGS = {'-Wno-pedantic', '-Wreturn-type', '-Wno-parentheses'}
DROP_SILENT = {'-fmodules-ts', '-fmodules', '-fmodule-header'}   # modules are set up by the RUN lines
DROP_NOTE = {'-fdiagnostics-show-caret': 'caret output is not checked by -verify'}

# dg-prune-output patterns that only remove notes / context lines in GCC
NOTE_PRUNES = ['in token sequence injected here', 'in expansion of macro', 'in expansion of',
               'required from here', 'In substitution of', 'substitution of deduced template arguments',
               'In injected member', 'there is 1 candidate', 'skipping', "in 'constexpr' expansion",
               'is declared here, after the template', 'the comparison reduces to', 'not writing module',
               'only user-provided constructors use it', 'declare a user-provided default constructor',
               'use a partial specialization', 'members can be added by the decorators']

HEADER_DIRECTIVES = {'dg-do', 'dg-options', 'dg-additional-options', 'dg-skip-if', 'dg-module-do',
                     'dg-additional-sources', 'dg-require-effective-target', 'dg-require-dll',
                     'dg-require-visibility'}

# ---------------------------------------------------------------- Tcl


class ConvError(Exception):
    pass


def tcl_backslash(s, i):
    """s[i] == '\\'; return (text, new_i)."""
    if i + 1 >= len(s):
        return '\\', i + 1
    d = s[i + 1]
    simple = {'a': '\a', 'b': '\b', 'f': '\f', 'n': '\n', 'r': '\r', 't': '\t', 'v': '\v'}
    if d in simple:
        return simple[d], i + 2
    if d == '\n':
        return ' ', i + 2
    if d in '01234567':
        m = re.match(r'[0-7]{1,3}', s[i + 1:])
        return chr(int(m.group(0), 8)), i + 1 + len(m.group(0))
    if d == 'x':
        m = re.match(r'[0-9a-fA-F]+', s[i + 2:])
        if m:
            return chr(int(m.group(0)[-2:], 16)), i + 2 + len(m.group(0))
    if d == 'u':
        m = re.match(r'[0-9a-fA-F]{1,4}', s[i + 2:])
        if m:
            return chr(int(m.group(0), 16)), i + 2 + len(m.group(0))
    return d, i + 2


def tcl_words(s):
    """Split a Tcl command tail into words with Tcl substitution rules (no command substitution)."""
    words = []
    i, n = 0, len(s)
    while True:
        while i < n and s[i] in ' \t':
            i += 1
        if i >= n:
            return words
        if s[i] == '"':
            i += 1
            out = []
            while True:
                if i >= n:
                    raise ConvError('Tcl: unterminated "')
                c = s[i]
                if c == '"':
                    i += 1
                    break
                if c == '\\':
                    t, i = tcl_backslash(s, i)
                    out.append(t)
                    continue
                if c == '[':
                    raise ConvError('Tcl: command substitution [...] in a quoted word')
                if c == '$' and i + 1 < n and (s[i + 1].isalnum() or s[i + 1] in '_{'):
                    raise ConvError('Tcl: variable substitution $ in a quoted word')
                out.append(c)
                i += 1
            words.append(('q', ''.join(out)))
        elif s[i] == '{':
            depth, j = 1, i + 1
            while j < n and depth:
                if s[j] == '\\':
                    j += 2
                    continue
                if s[j] == '{':
                    depth += 1
                elif s[j] == '}':
                    depth -= 1
                j += 1
            if depth:
                raise ConvError('Tcl: unbalanced {')
            words.append(('b', s[i + 1:j - 1].replace('\\\n', ' ')))
            i = j
        else:
            out = []
            while i < n and s[i] not in ' \t':
                if s[i] == '\\':
                    t, i = tcl_backslash(s, i)
                    out.append(t)
                else:
                    if s[i] == '[':
                        raise ConvError('Tcl: command substitution in a bare word')
                    out.append(s[i])
                    i += 1
            words.append(('w', ''.join(out)))


DG_LINE_RE = re.compile(r'^(.*)\{[ \t]+(dg-[-a-z]+)[ \t]+(.*)[ \t]+\}([^}]*)$')   # dejagnu dg-get-options


def find_directive(line):
    m = DG_LINE_RE.match(line)
    if not m:
        return None
    return {'prefix': m.group(1), 'name': m.group(2), 'args': m.group(3), 'suffix': m.group(4),
            'brace_pos': len(m.group(1))}

# ---------------------------------------------------------------- regex: Tcl ARE -> atoms

ERE_SPECIAL = set('.[]()*+?^$|\\')


def ere_char(c):
    if c == '{':
        return '[{]'
    if c == '}':
        return '[}]'
    if c == '\n':
        return '\\n'
    if c in ERE_SPECIAL:
        return '\\' + c
    return c


class Atom:
    __slots__ = ('kind', 'val', 'unit')

    def __init__(self, kind, val='', unit=True):
        self.kind, self.val, self.unit = kind, val, unit   # kind: lit, re, nl, cr

    def ere(self):
        if self.kind == 'lit':
            return ''.join(ere_char(c) for c in self.val)
        if self.kind == 're':
            return self.val
        if self.kind == 'nl':
            return '\\n'
        raise ConvError('regex: carriage return inside a group')

    def __repr__(self):
        return '%s(%r)' % (self.kind, self.val)


def class_escape(d):
    return {'d': '[0-9]', 'D': '[^0-9]', 's': '[[:space:]]', 'S': '[^[:space:]]',
            'w': '[[:alnum:]_]', 'W': '[^[:alnum:]_]'}[d]


def parse_bracket(rx, i):
    """rx[i] == '['; return (Atom, new_i)."""
    j = i + 1
    neg = False
    if j < len(rx) and rx[j] == '^':
        neg = True
        j += 1
    chars, classes, ranges = [], [], []
    first = True
    while True:
        if j >= len(rx):
            raise ConvError('regex: unterminated [')
        c = rx[j]
        if c == ']' and not first:
            j += 1
            break
        first = False
        if c == '[' and j + 1 < len(rx) and rx[j + 1] in ':.=':
            k = rx.find(rx[j + 1] + ']', j + 2)
            if k < 0:
                raise ConvError('regex: bad [: :]')
            classes.append(rx[j:k + 2])
            j = k + 2
            continue
        if c == '\\' and j + 1 < len(rx):
            d = rx[j + 1]
            j += 2
            if d == 'n':
                chars.append('\n')
            elif d == 'r':
                chars.append('\r')
            elif d == 't':
                chars.append('\t')
            elif d in 'dsw':
                classes.append({'d': '[:digit:]', 's': '[:space:]', 'w': '[:alnum:]_'}[d])
            elif d.isalnum():
                raise ConvError('regex: escape \\%s in brackets' % d)
            else:
                chars.append(d)
            continue
        if j + 2 < len(rx) and rx[j + 1] == '-' and rx[j + 2] != ']':
            lo, hi = c, rx[j + 2]
            if hi == '\\':
                raise ConvError('regex: escaped range end')
            ranges.append(lo + '-' + hi)
            j += 3
            continue
        chars.append(c)
        j += 1
    cs = set(chars)
    if not classes and not ranges:
        if not neg and cs and cs <= {'\n', '\r'}:
            return Atom('nl'), j
        if neg and cs == {'\n'} or neg and cs == {'\n', '\r'}:
            return Atom('re', '.'), j
    if '\n' in cs or '\r' in cs:
        if neg:
            cs -= {'\n', '\r'}
        else:
            raise ConvError('regex: newline inside a bracket expression')
    body = ''
    if ']' in cs:
        body += ']'
    body += ''.join(sorted(c for c in cs if c not in ']-^'))
    body += ''.join(ranges) + ''.join(classes)
    if '^' in cs:
        body += '^'
    if '-' in cs:
        body += '-'
    if not body:
        raise ConvError('regex: empty bracket')
    return Atom('re', '[' + ('^' if neg else '') + body + ']'), j


def quantify(cur, q):
    if not cur:
        raise ConvError('regex: quantifier without operand')
    a = cur.pop()
    if a.kind == 'lit' and len(a.val) > 1:
        cur.append(Atom('lit', a.val[:-1]))
        a = Atom('lit', a.val[-1])
    if a.kind == 'nl':
        cur.append(Atom('nl'))
        return
    if a.kind == 'cr':
        if q in ('?', '*') or q.startswith('{0'):
            return
        cur.append(a)
        return
    u = a.ere()
    if not a.unit:
        u = '(' + u + ')'
    if q in ('*', '+', '?'):
        cur.append(Atom('re', u + q, unit=False))
        return
    m = re.match(r'\{(\d+)(,(\d*))?\}$', q)
    lo = int(m.group(1))
    if m.group(2) is None:
        hi = lo
    elif m.group(3) == '':
        hi = None
    else:
        hi = int(m.group(3))
    s = u * lo
    if hi is None:
        s += u + '*'
    else:
        if hi < lo or hi - lo > 20:
            raise ConvError('regex: bound {%s}' % q)
        s += (u + '?') * (hi - lo)
    cur.append(Atom('re', s, unit=False))


def parse_seq(rx, i, in_group):
    branches = [[]]
    n = len(rx)
    while i < n:
        c = rx[i]
        cur = branches[-1]
        if c == ')':
            if in_group:
                return branches, i
            raise ConvError('regex: unbalanced )')
        if c == '|':
            branches.append([])
            i += 1
            continue
        if c == '\\':
            if i + 1 >= n:
                raise ConvError('regex: trailing backslash')
            d = rx[i + 1]
            i += 2
            if d in 'dDsSwW':
                cur.append(Atom('re', class_escape(d)))
            elif d == 'n':
                cur.append(Atom('nl'))
            elif d == 'r':
                cur.append(Atom('cr'))
            elif d == 't':
                cur.append(Atom('lit', '\t'))
            elif d == 'm':
                cur.append(Atom('re', '[[:<:]]'))
            elif d == 'M':
                cur.append(Atom('re', '[[:>:]]'))
            elif d.isalnum():
                raise ConvError('regex: unsupported escape \\%s' % d)
            else:
                cur.append(Atom('lit', d))
            continue
        if c == '[':
            a, i = parse_bracket(rx, i)
            cur.append(a)
            continue
        if c == '(':
            j = i + 1
            if rx.startswith('?:', j):
                j += 2
            elif j < n and rx[j] == '?':
                raise ConvError('regex: (? construct')
            inner, j = parse_seq(rx, j, True)
            if j >= n or rx[j] != ')':
                raise ConvError('regex: unbalanced (')
            i = j + 1
            if all(b and all(a.kind in ('nl', 'cr') for a in b) for b in inner) and any(
                    a.kind == 'nl' for b in inner for a in b):
                cur.append(Atom('nl'))
            else:
                cur.append(Atom('re', '(' + '|'.join(''.join(a.ere() for a in b) for b in inner) + ')'))
            continue
        if c in '*+?':
            quantify(cur, c)
            i += 1
            if i < n and rx[i] == '?':      # non-greedy: same match/no-match result
                i += 1
            continue
        if c == '{':
            m = re.match(r'\{\d+(,\d*)?\}', rx[i:])
            if m:
                quantify(cur, m.group(0))
                i += len(m.group(0))
                if i < n and rx[i] == '?':
                    i += 1
                continue
            cur.append(Atom('lit', '{'))
            i += 1
            continue
        if c == '.':
            cur.append(Atom('re', '.'))
            i += 1
            continue
        if c == '^' or c == '$':
            raise ConvError('regex: anchor %s' % c)
        if cur and cur[-1].kind == 'lit':
            cur[-1].val += c
        else:
            cur.append(Atom('lit', c))
        i += 1
    if in_group:
        raise ConvError('regex: unbalanced (')
    return branches, i


def are_atoms(rx):
    if rx.startswith('***=') or rx.startswith('***:') or rx.startswith('(?'):
        raise ConvError('regex: ARE director %s' % rx[:4])
    branches, _ = parse_seq(rx, 0, False)
    if len(branches) > 1:
        if any(a.kind in ('nl', 'cr') for b in branches for a in b):
            raise ConvError('regex: newline in a top-level alternation')
        return [Atom('re', '(' + '|'.join(''.join(a.ere() for a in b) for b in branches) + ')')]
    out = []
    for a in branches[0]:
        if out and a.kind == 'lit' and out[-1].kind == 'lit':
            out[-1] = Atom('lit', out[-1].val + a.val)
        else:
            out.append(a)
    return out

# ---------------------------------------------------------------- rendering


def render_verify(atoms):
    """Return (is_regex, content) for an expected-* directive."""
    if any(a.kind == 'cr' for a in atoms):
        raise ConvError('regex: carriage return in a diagnostic pattern')
    plain = all(a.kind in ('lit', 'nl') for a in atoms)
    if plain:
        s = ''.join(a.val if a.kind == 'lit' else '\n' for a in atoms)
        bad = (s.startswith('{') or s.endswith('}') or '{{' in s or '}}' in s or '\\n' in s or
               '*/' in s)
        if not bad:
            return False, s.replace('\n', '\\n')
    # regex form: literal text outside {{ }}, braces and backslash-n as regex atoms
    parts = []          # (is_re, text)

    def add(is_re, t):
        if parts and parts[-1][0] == is_re:
            parts[-1] = (is_re, parts[-1][1] + t)
        else:
            parts.append((is_re, t))
    for a in atoms:
        if a.kind == 'lit':
            v = a.val
            for k, c in enumerate(v):
                if c in '{}':
                    add(True, ere_char(c))
                elif c == '\\' and k + 1 < len(v) and v[k + 1] == 'n':
                    add(True, '[\\]')
                elif c == '\n':
                    add(False, '\\n')
                elif c == '*' and k + 1 < len(v) and v[k + 1] == '/':
                    add(True, '[*]')
                else:
                    add(False, c)
        elif a.kind == 'nl':
            add(False, '\\n')
        else:
            add(True, a.val)
    if not any(p[0] for p in parts):
        raise ConvError('internal: regex form without regex')
    return True, ''.join('{{' + t + '}}' if r else t for r, t in parts)


def verify_directive(kind, atoms, loc, count=None):
    is_re, content = render_verify(atoms)
    d = 'expected-' + kind + ('-re' if is_re else '')
    if loc:
        d += '@' + loc
    if count:
        d += ' ' + count
    if not is_re and content.startswith('{'):
        raise ConvError('internal: plain content starts with {')
    return d + ' {{' + content + '}}'


def render_filecheck_piece(atoms):
    parts = []

    def add(is_re, t):
        if parts and parts[-1][0] == is_re:
            parts[-1] = (is_re, parts[-1][1] + t)
        else:
            parts.append((is_re, t))
    for a in atoms:
        if a.kind == 'lit':
            v = a.val
            for k, c in enumerate(v):
                prev = v[k - 1] if k else ''
                nxt = v[k + 1] if k + 1 < len(v) else ''
                if (c == '{' and ('{' in (prev, nxt))) or (c == '[' and ('[' in (prev, nxt))):
                    add(True, ere_char(c) if c == '{' else '\\[')
                else:
                    add(False, c)
        elif a.kind == 're':
            add(True, a.val)
        elif a.kind == 'cr':
            continue
        else:
            raise ConvError('internal: newline inside a CHECK piece')
    s = ''.join('{{' + t + '}}' if r else t for r, t in parts)
    return s


def output_checks(pattern):
    """Concatenated dg-output regex -> list of FileCheck lines (without comment prefix)."""
    atoms = are_atoms(pattern)
    pieces = [[]]
    for a in atoms:
        if a.kind == 'nl':
            pieces.append([])
        else:
            pieces[-1].append(a)
    while pieces and not pieces[-1]:
        pieces.pop()
    lines = []
    for k, p in enumerate(pieces):
        txt = render_filecheck_piece(p).strip()
        if k == 0:
            if not txt:
                continue
            lines.append('CHECK: ' + txt)
        elif not txt:
            lines.append('CHECK-EMPTY:')
        else:
            lines.append(('CHECK-NEXT: ' if lines else 'CHECK: ') + txt)
    if not lines:
        raise ConvError('dg-output: empty pattern')
    return lines

# ---------------------------------------------------------------- per-file conversion


def defang(s):
    return s.replace('expected-', 'expected_').replace('RUN:', 'RUN;').replace('CHECK', 'CHECK_') \
            .replace('REQUIRES:', 'REQUIRES;').replace('UNSUPPORTED:', 'UNSUPPORTED;')


class TestConv:
    def __init__(self, sub, name, text):
        self.sub, self.name = sub, name
        self.lines = text.split('\n')
        if self.lines and self.lines[-1] == '':
            self.lines.pop()
        self.manual = []        # reasons
        self.caveats = []
        self.notes = []         # informational (not counted as caveats)
        self.kind = 'compile'
        self.std = '-std=c++26'
        self.opts = []          # GCC options in order
        self.skip = []          # lit REQUIRES/UNSUPPORTED lines
        self.sources = []
        self.module_cmi = None
        self.dstats = collections.Counter()   # (directive, mapping)
        self.expects = 0
        self.notes_checked = 0
        self.outputs = []
        self.prune_nonnote = []
        self.prune_any = False
        self.excess = False
        self.includes = []
        self.local_includes = []
        self.dirs = {}
        self.check_lines = []
        self.flags = ['-std=c++26', '-freflection', '-ftoken-injection']
        self.line_sensitive = False

    def stat(self, d, how):
        self.dstats[(d, how)] += 1

    def parse_target(self, args, dline, is_header=False):
        """args: list of Tcl words after the message. Returns target line (orig numbering) or 0/None."""
        target = dline
        if len(args) >= 3:
            sel = args[2][1].split()
            if not sel:
                pass
            elif sel[0] == 'target':
                rest = ' '.join(sel[1:])
                if rest not in ('*-*-*', 'c++26', 'c++20', 'c++23'):
                    raise ConvError('target selector "%s" on a diagnostic' % rest)
            elif sel[0] == 'xfail':
                raise ConvError('xfail selector on a diagnostic')
            else:
                raise ConvError('selector "%s"' % args[2][1])
        if len(args) >= 4:
            ln = args[3][1]
            if ln == '.':
                target = dline
            elif re.match(r'^\.[-+]\d+$', ln):
                target = dline + int(ln[1:])
            elif re.match(r'^\d+$', ln):
                target = int(ln)
            else:
                raise ConvError('line spec %r' % ln)
        return target

    def convert(self):
        L = self.lines
        n = len(L)
        dirs = {}              # line index (1-based) -> directive dict
        in_multi = False
        for k, line in enumerate(L, 1):
            m = re.search(r'#include\s*([<"][^>"]+[>"])', line)
            if m and line.lstrip().startswith('#'):
                self.includes.append(m.group(1))
                if m.group(1).startswith('"'):
                    self.local_includes.append(m.group(1)[1:-1])
            d = find_directive(line)
            if not d:
                if 'dg-' in line and re.search(r'\{\s*dg-[a-z]', line):
                    self.manual.append('unparsed dg directive on line %d' % k)
                continue
            dirs[k] = d
        # first pass: header directives
        for k, d in dirs.items():
            name = d['name']
            try:
                words = tcl_words(d['args'])
            except ConvError as e:
                self.manual.append('%s (line %d)' % (e, k))
                d['failed'] = True
                continue
            d['words'] = words
            if name in ('dg-do', 'dg-module-do'):
                act = words[0][1] if words else ''
                if act == 'run':
                    self.kind = 'run'
                elif act in ('compile', 'assemble', 'preprocess'):
                    self.kind = 'compile' if self.kind != 'run' else 'run'
                    if act != 'compile':
                        self.caveats.append('dg-do %s mapped to -fsyntax-only' % act)
                else:
                    self.manual.append('dg-do %s' % act)
                if len(words) > 1:
                    sel = words[1][1].strip()
                    if sel in ('target c++26', 'target *-*-*'):
                        pass
                    elif re.match(r'^target \{ *c\+\+26 *&& *lp64 *\}$', sel):
                        self.caveats.append('target lp64 dropped (64-bit hosts only)')
                    else:
                        self.manual.append('dg-do selector "%s"' % sel)
                self.stat(name, 'RUN line (%s)' % act)
            elif name in ('dg-options', 'dg-additional-options'):
                if name == 'dg-options':
                    self.notes.append('dg-options (replaces -pedantic-errors default)')
                for w in words[:1]:
                    self.opts += w[1].split()
                if len(words) > 1:
                    self.manual.append('%s with a selector' % name)
                self.stat(name, 'RUN flags')
            elif name == 'dg-skip-if':
                reason = words[0][1] if words else ''
                sel = words[1][1].strip() if len(words) > 1 else ''
                if sel == '*-*-*' and len(words) <= 2:
                    m = re.search(r'\(([a-z0-9-]+)\)\s*$', reason)
                    if m:
                        self.skip.append('REQUIRES: token-injection-%s' % m.group(1))
                    else:
                        self.skip.append('UNSUPPORTED: true')
                    self.skip_reason = reason
                    self.caveats.append('skipped on all targets in GCC (dg-skip-if "%s")' % reason)
                    self.stat(name, 'REQUIRES: token-injection-<tag> / UNSUPPORTED: true')
                else:
                    self.manual.append('dg-skip-if with selector %r' % sel)
                    self.stat(name, 'manual')
            elif name == 'dg-additional-sources':
                self.sources += words[0][1].split()
                self.stat(name, 'extra source on the RUN line (Inputs/)')
            elif name == 'dg-require-visibility':
                self.notes.append('dg-require-visibility dropped (ELF hosts)')
                self.stat(name, 'dropped')
            elif name == 'dg-module-cmi':
                w = words[0][1] if words else ''
                if not w.startswith('!'):
                    self.module_cmi = w
                self.stat(name, 'dropped (module interface built by RUN lines)')
        self.process_options()
        # second pass: body directives
        self.repl = {}         # line -> replacement text (whole line) or None (delete)
        self.diag = []         # (line, kind, atoms, target)
        multi_open = None
        for k, d in sorted(dirs.items()):
            name = d['name']
            if d.get('failed'):
                continue
            words = d['words']
            if name in ('dg-error', 'dg-warning', 'dg-message', 'dg-bogus'):
                kind = {'dg-error': 'error', 'dg-warning': 'warning', 'dg-message': 'note',
                        'dg-bogus': None}[name]
                try:
                    msg = words[0][1] if words else ''
                    target = self.parse_target(words, k)
                    if kind is None:
                        self.stat(name, 'dropped (default under -verify)')
                        d['drop'] = True
                        continue
                    mcol = re.match(r'^(\d+):', msg)
                    if mcol:
                        msg = msg[len(mcol.group(0)):]
                        self.caveats.append('column number dropped (line %d)' % k)
                    atoms = are_atoms(msg) if msg else [Atom('lit', '')]
                    is_re, _ = render_verify(atoms)
                    d['diag'] = (kind, atoms, target)
                    self.expects += 1
                    if kind == 'note':
                        self.notes_checked += 1
                    loc = 'own line' if target == k else ('line 0' if target == 0 else 'other line')
                    self.stat(name, 'expected-%s%s (%s)' % (kind, '-re' if is_re else '', loc))
                except ConvError as e:
                    self.manual.append('%s: %s (line %d)' % (name, e, k))
                    self.stat(name, 'manual')
            elif name == 'dg-output':
                if self.kind != 'run':
                    self.caveats.append('dg-output in a non-run test')
                self.outputs.append(words[0][1] if words else '')
                self.stat(name, 'CHECK lines')
            elif name == 'dg-prune-output':
                pat = words[0][1] if words else ''
                self.prune_any = True
                if not any(p in pat or pat in p for p in NOTE_PRUNES):
                    self.prune_nonnote.append(pat)
                self.stat(name, 'dropped')
            elif name == 'dg-excess-errors':
                self.excess = True
                self.stat(name, '-verify-ignore-unexpected=error')
            elif name == 'dg-final':
                inner = words[0][1].split()[0] if words else '?'
                self.manual.append('dg-final %s (dump/assembler scan)' % inner)
                self.stat(name, 'manual (%s)' % inner)
            elif name in ('dg-begin-multiline-output', 'dg-end-multiline-output'):
                if name == 'dg-begin-multiline-output':
                    self.manual.append('dg-begin-multiline-output (caret/source-line output)')
                self.stat(name, 'manual')
            elif name in HEADER_DIRECTIVES or name in ('dg-module-cmi', 'dg-require-visibility'):
                pass
            else:
                self.manual.append('unknown directive %s' % name)
                self.stat(name, 'manual')
        self.dirs = dirs
        if self.outputs:
            try:
                self.check_lines = output_checks(''.join(self.outputs))
            except ConvError as e:
                self.manual.append('dg-output: %s' % e)
                self.check_lines = []
        else:
            self.check_lines = []
        if self.prune_nonnote:
            for p in self.prune_nonnote:
                self.caveats.append('dg-prune-output "%s" may remove an error/warning in GCC' % p)
        if self.prune_any and self.notes_checked:
            self.caveats.append('dg-prune-output removes notes, but the test checks notes: '
                                'Clang will see the pruned notes as unexpected')
        if self.excess:
            self.caveats.append('dg-excess-errors: -verify-ignore-unexpected=error added')
        if self.sources:
            self.caveats.append('dg-additional-sources: %s compiled from Inputs/' % ' '.join(self.sources))
        for inc in self.local_includes:
            if '/' in inc:
                self.caveats.append('#include "%s" points into the GCC tree' % inc)

    def process_options(self):
        feats = set()
        extra = []
        for o in self.opts:
            if o.startswith('-std='):
                self.std = o
                if o not in ('-std=c++26', '-std=gnu++26'):
                    self.caveats.append('%s kept' % o)
                continue
            if o in ('-freflection', '-ftoken-injection'):
                feats.add(o)
                continue
            if any(o == p or (p.endswith('=') and o.startswith(p)) for p in KEEP_PREFIXES):
                key = o if not '=' in o else o.split('=')[0] + '='
                feats.add(key)
                if o not in extra:
                    extra.append(o)
                continue
            if o in KEEP_WARNINGS or re.match(r'^-W|^-O\d?$|^-fvisibility=', o):
                if o not in extra:
                    extra.append(o)
                if o not in KEEP_WARNINGS:
                    self.notes.append('GCC option %s kept as is' % o)
                continue
            if o == '-save-temps':
                self.notes.append('option -save-temps dropped (assembler scans are manual)')
                continue
            if o in DROP_SILENT:
                continue
            if o in DROP_NOTE:
                self.notes.append('option %s dropped: %s' % (o, DROP_NOTE[o]))
                continue
            self.caveats.append('unknown GCC option %s dropped' % o)
        # implications
        changed = True
        while changed:
            changed = False
            for f in list(feats):
                for g in IMPLIES.get(f, []):
                    if g not in feats:
                        feats.add(g)
                        changed = True
        base = [self.std]
        if '-freflection' in feats:
            base.append('-freflection')
        if '-ftoken-injection' in feats:
            base.append('-ftoken-injection')
        else:
            self.notes.append('no -ftoken-injection (as in GCC: the options do not imply it)')
        self.flags = base + extra
        self.feature_flags = [f for f in self.flags if not f.startswith('-std=')]

    # -------- output assembly
    def body(self, header_len_fn, part_prefix=''):
        """Return (header_lines, body_lines) with line mapping applied."""
        L = self.lines
        n = len(L)
        # preamble: leading comment/blank lines
        pre_end = 0
        for k, line in enumerate(L, 1):
            s = line.strip()
            if s == '' or s.startswith('//'):
                pre_end = k
            else:
                break
        targets = set()
        for k, d in self.dirs.items():
            if 'diag' in d:
                targets.add(d['diag'][2])
        delete = set()
        for k, d in self.dirs.items():
            pure = d['prefix'].strip() in ('//',) and d['suffix'].strip() == ''
            if d['name'] in HEADER_DIRECTIVES and pure and k <= pre_end and k not in targets:
                delete.add(k)
        return delete

    def emit(self, header, delete, extra_tail=None):
        """header: list of header lines; returns full text."""
        L = self.lines
        R = len(delete)
        K = len(header)
        pad = max(0, R - K)
        header = header + ['//'] * pad
        K = len(header)
        newno = {}
        cur = K
        for k in range(1, len(L) + 1):
            if k in delete:
                continue
            cur += 1
            newno[k] = cur
        if K - R != 0 and self.line_sensitive:
            self.caveats.append('line numbers shift by %+d and the test uses __LINE__/source_location' % (K - R))
        out = list(header)
        for k in range(1, len(L) + 1):
            if k in delete:
                continue
            line = L[k - 1]
            d = self.dirs.get(k)
            if d is not None:
                pos = d['brace_pos']
                pre, suf = d['prefix'], d['suffix']
                orig = line[pos:len(line) - len(suf)]
                if 'diag' in d:
                    kind, atoms, target = d['diag']
                    if target == 0:
                        loc = '*:*'
                    else:
                        if target not in newno:
                            self.manual.append('target line %d of line %d was removed' % (target, k))
                            loc = None
                        else:
                            off = newno[target] - newno[k]
                            if target < 1 or target > len(L):
                                self.manual.append('target line %d out of range' % target)
                            loc = '' if off == 0 else ('+%d' % off if off > 0 else '-%d' % -off)
                    txt = verify_directive(kind, atoms, loc)
                    line = pre + txt + suf
                elif d['name'] == 'dg-output':
                    line = pre + 'dg2lit: dg-output, see the CHECK lines at the end' + suf
                elif d['name'] in ('dg-begin-multiline-output', 'dg-end-multiline-output'):
                    line = pre + defang('dg2lit-manual: ' + orig) + suf
                else:
                    line = pre + defang('dg2lit: was ' + orig) + suf
            out.append(line)
        if extra_tail:
            out += extra_tail
        return out


# Flags the driver takes as they are; the others reach -cc1 through -Xclang.
DRIVER_FLAGS = re.compile(r'^(-std=|-freflection$|-ftoken-injection$|-fproc-macro$|-W|-O|-I$|%S/Inputs$)')


def uses_std_library(t):
    """Whether the test includes a standard header. The GCC tests are written for GCC's <meta>, which is
    part of libstdc++ and brings much of it (std::size_t, initializer lists, string_view; exceptions are on):
    they run with a standard library. Clang's tests of <meta> without a library are its own."""
    return any(i.startswith('<') for i in t.includes)


def driver_args(args):
    out = []
    for a in args:
        out += [a] if DRIVER_FLAGS.match(a) else ['-Xclang', a]
    return ' '.join(out)


# Tests that include a standard header (REQUIRES: cxx-stdlib) compile through the driver with the
# library lit.cfg.py finds; run tests (REQUIRES: cxx-stdlib-run) also link and run with it, every step
# through the driver. -cc1 options reach the frontend with -Xclang (driver_args).
STDLIB_CC = '%clang %{cxx-stdlib}'
RUN_CC = '%clangxx %{cxx-stdlib-run}'


def is_line_sensitive(text):
    return bool(re.search(r'__LINE__|source_location|\.line\(\)', text))


def convert_file(sub, name, text, src_rel, opts):
    t = TestConv(sub, name, text)
    t.line_sensitive = is_line_sensitive(text)
    try:
        t.convert()
    except ConvError as e:
        t.manual.append(str(e))
        t.dirs = getattr(t, 'dirs', {})
    delete = t.body(None)
    inputs_flag = []
    if t.local_includes or t.sources:
        inputs_flag = ['-I', '%S/Inputs']
    flags = ' '.join(t.flags + inputs_flag)
    ignore = []
    if t.expects and not t.notes_checked and (opts.ignore_notes == 'no-notes'):
        ignore.append('-verify-ignore-unexpected=note')
        t.notes.append('-verify-ignore-unexpected=note (the test checks no notes)')
    elif opts.ignore_notes == 'always':
        ignore.append('-verify-ignore-unexpected=note')
    if t.excess:
        ignore.append('-verify-ignore-unexpected=error')
    run = []
    verify_opts = ' '.join(['-verify'] + ignore)
    std_library = uses_std_library(t)
    if t.kind == 'compile' and t.sources:
        t.caveats.append('dg-additional-sources in a compile test: extra sources ignored')
    if t.kind == 'compile' or t.expects or t.excess:
        if std_library:
            run.append('RUN: %s %s -fsyntax-only %s %%s' %
                       (STDLIB_CC, driver_args(t.flags + inputs_flag), driver_args(['-verify'] + ignore)))
        else:
            run.append('RUN: %%clang_cc1 %s -fsyntax-only %s %%s' % (flags, verify_opts))
    if t.kind == 'run':
        srcs = ' '.join(['%s'] + ['%%S/Inputs/%s' % s for s in t.sources])
        run.append('RUN: %s %s %s -o %%t' % (RUN_CC, driver_args(t.flags + inputs_flag), srcs))
        run.append('RUN: %t | FileCheck %s' if t.check_lines else 'RUN: %t')
    header = ['// Converted from gcc/testsuite/g++.dg/%s by dg2lit.py' % src_rel]
    for r in dict.fromkeys(t.manual):
        header.append('// DG2LIT-MANUAL: ' + defang(r))
    if t.kind == 'run':
        header.append('// REQUIRES: cxx-stdlib-run')
    elif std_library:
        header.append('// REQUIRES: cxx-stdlib')
    for s in t.skip:
        header.append('// ' + s)
    for r in run:
        header.append('// ' + r)
    if (t.kind == 'compile' or t.expects) and not t.expects:
        header.append('// expected-no-diagnostics')
    tail = None
    if t.check_lines:
        tail = ['', '// dg-output of the original test:'] + ['// ' + c for c in t.check_lines]
    if t.line_sensitive and len(header) > len(delete):
        # keep the line numbers of the original: only the first line(s) on top, the rest at the end
        top = [h for h in header if h.startswith('// Converted') or h.startswith('// DG2LIT-MANUAL')]
        rest = [h for h in header if h not in top]
        if len(top) <= len(delete):
            header = top
            tail = (tail or []) + ['', '// RUN lines at the end: the test depends on its line numbers'] + rest
            t.notes.append('RUN lines at the end of the file (line numbers kept for __LINE__/source_location)')
    try:
        out = t.emit(header, delete, tail)
    except ConvError as e:
        t.manual.append(str(e))
        out = t.emit(header[:1] + ['// DG2LIT-MANUAL: ' + defang(str(e))] + header[1:], delete, tail)
    # manual reasons discovered during emit must appear in the header
    hdr_manual = set(l for l in out if l.startswith('// DG2LIT-MANUAL: '))
    missing = [r for r in dict.fromkeys(t.manual) if '// DG2LIT-MANUAL: ' + defang(r) not in hdr_manual]
    if missing:
        out = out[:1] + ['// DG2LIT-MANUAL: ' + defang(r) for r in missing] + out[1:]
    return t, '\n'.join(out) + '\n'


def convert_module_group(stem, parts, src_dir, opts):
    """parts: list of (name, text) sorted (_a, _b, ...)."""
    convs = []
    for name, text in parts:
        t = TestConv('modules', name, text)
        t.line_sensitive = False
        try:
            t.convert()
        except ConvError as e:
            t.manual.append(str(e))
        convs.append(t)
    run = ['RUN: rm -rf %t', 'RUN: split-file --leading-lines %s %t']
    has_run = any(t.kind == 'run' for t in convs)
    std_library = any(uses_std_library(t) for t in convs)
    # A .H part is a header unit (GCC: -fmodule-header), built with the driver's -fmodule-header and
    # loaded by the later parts with -fmodule-file=<pcm> (no object: header units have no code of their own).
    header_units = any(name.endswith('.H') for name, _ in parts)
    # A group that runs a program, includes a standard header or has a header unit builds every step through
    # the driver with the library (the module, its object and its importers with the same options); the
    # others use -cc1.
    use_driver = has_run or std_library or header_units
    pcms = []
    hus = []
    files = []
    for t, (name, _) in zip(convs, parts):
        flags = ' '.join(t.flags)
        dflags = driver_args(t.flags)
        base = name[:-2]
        ignore = []
        if t.expects and not t.notes_checked:
            ignore.append('-verify-ignore-unexpected=note')
        vopts = ' '.join(['-verify'] + ignore)
        dvopts = driver_args(['-verify'] + ignore)
        modfiles = ' '.join(['-fmodule-file=%s=%%t/%s.pcm' % (m, m) for m in pcms] +
                            ['-fmodule-file=%%t/%s.pcm' % h for h in hus] +
                            ['-Wno-experimental-header-units'] * bool(hus))
        if name.endswith('.H'):
            fname = name
            run.append(re.sub(r'  +', ' ', 'RUN: %s %s %s -fmodule-header %s %%t/%s -o %%t/%s.pcm' %
                              (STDLIB_CC, dflags, modfiles, dvopts, fname, base)))
            hus.append(base)
        elif t.module_cmi:
            fname = base + '.cppm'
            if use_driver:
                run.append('RUN: %s %s %s --precompile %s %%t/%s -o %%t/%s.pcm' %
                           (STDLIB_CC, dflags, modfiles, dvopts, fname, t.module_cmi))
            else:
                run.append('RUN: %%clang_cc1 %s %s -emit-module-interface %s %%t/%s -o %%t/%s.pcm' %
                           (flags, modfiles, vopts, fname, t.module_cmi))
            run[-1] = re.sub(r'  +', ' ', run[-1])
            pcms.append(t.module_cmi)
        else:
            fname = base + '.cpp'
            if t.kind == 'compile' or t.expects:
                if use_driver:
                    run.append('RUN: %s %s %s -fsyntax-only %s %%t/%s' %
                               (STDLIB_CC, dflags, modfiles, dvopts, fname))
                else:
                    run.append('RUN: %%clang_cc1 %s %s -fsyntax-only %s %%t/%s' %
                               (flags, modfiles, vopts, fname))
                run[-1] = re.sub(r'  +', ' ', run[-1])
            if t.kind == 'run':
                objs = []
                for m in pcms:
                    run.append('RUN: %s %s -c %%t/%s.pcm -o %%t/%s.o' % (STDLIB_CC, dflags, m, m))
                    objs.append('%%t/%s.o' % m)
                run.append(re.sub(r'  +', ' ', 'RUN: %s %s %s %%t/%s %s -o %%t/%s.out' %
                                  (RUN_CC, dflags, modfiles, fname, ' '.join(objs), base)))
                run.append('RUN: %%t/%s.out' % base + (' | FileCheck %s' if t.check_lines else ''))
        files.append(fname)
        if t.kind == 'run' and not t.module_cmi and not name.endswith('.H'):
            t.notes.append('module importer run test')
    header = ['// Converted from gcc/testsuite/g++.dg/modules/%s by dg2lit.py' %
              ', '.join(n for n, _ in parts)]
    for t in convs:
        for r in dict.fromkeys(t.manual):
            header.append('// DG2LIT-MANUAL: %s: %s' % (t.name, defang(r)))
    if has_run:
        header.append('// REQUIRES: cxx-stdlib-run')
    elif std_library:
        header.append('// REQUIRES: cxx-stdlib')
    header += ['// ' + r for r in run]
    out = list(header)
    for t, fname in zip(convs, files):
        out.append('')
        out.append('//--- ' + fname)
        delete = t.body(None)
        ph = []
        if (t.kind == 'compile' or t.expects or t.module_cmi) and not t.expects:
            ph.append('// expected-no-diagnostics')
        tail = None
        if t.check_lines:
            tail = [''] + ['// ' + c for c in t.check_lines]
        body = t.emit(ph, delete, tail)
        out += body
    agg = TestConv('modules', stem, '')
    for t in convs:
        agg.manual += ['%s: %s' % (t.name, m) for m in t.manual]
        agg.caveats += ['%s: %s' % (t.name, c) for c in t.caveats]
        agg.notes += t.notes
        agg.dstats.update(t.dstats)
        agg.includes += t.includes
        agg.flags = convs[0].flags
        agg.kind = 'run' if has_run else 'compile'
    agg.caveats.append('module test assembled with split-file (%d parts)' % len(parts))
    return agg, '\n'.join(out) + '\n'

# ---------------------------------------------------------------- driver


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--src', required=True, help='gcc/testsuite/g++.dg of the GCC fork')
    ap.add_argument('--dst', required=True, help='output root (gets clang/test/TokenInjection/gcc/...)')
    ap.add_argument('--report', required=True, help='Markdown summary to write')
    ap.add_argument('--ignore-notes', choices=['no-notes', 'always', 'never'], default='no-notes',
                    help='when to add -verify-ignore-unexpected=note (default: tests that check no notes)')
    opts = ap.parse_args()

    root = os.path.join(opts.dst, 'clang', 'test', 'TokenInjection', 'gcc')
    produced = set()
    results = []          # dicts

    def write(path, content):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        old = None
        if os.path.exists(path):
            with open(path, encoding='utf-8', errors='surrogateescape') as f:
                old = f.read()
        if old != content:
            with open(path, 'w', encoding='utf-8', errors='surrogateescape') as f:
                f.write(content)
        produced.add(os.path.abspath(path))

    def copy_input(sub, srcdir, fname):
        src = os.path.join(srcdir, fname)
        if not os.path.isfile(src):
            return False
        with open(src, encoding='utf-8', errors='surrogateescape') as f:
            write(os.path.join(root, sub, 'Inputs', fname), f.read())
        return True

    aux_used = collections.defaultdict(set)
    for sub in SUBDIRS:
        srcdir = os.path.join(opts.src, sub)
        names = sorted(os.listdir(srcdir))
        for name in names:
            if not name.endswith('.C'):
                continue
            with open(os.path.join(srcdir, name), encoding='utf-8', errors='surrogateescape') as f:
                text = f.read()
            t, out = convert_file(sub, name, text, '%s/%s' % (sub, name), opts)
            write(os.path.join(root, sub, name[:-2] + '.cpp'), out)
            for inc in t.local_includes + t.sources:
                if '/' not in inc:
                    if copy_input(sub, srcdir, inc):
                        aux_used[sub].add(inc)
                    else:
                        t.caveats.append('local file %s not found' % inc)
            results.append(summarize(t, sub, name))
        for name in names:
            if not name.endswith('.C') and name not in aux_used[sub]:
                results.append({'dir': sub, 'name': name, 'status': 'aux-unused', 'manual': [], 'caveats': [],
                                'notes': [], 'dstats': {}, 'includes': [], 'flags': [], 'kind': 'aux'})
    # modules
    mdir = os.path.join(opts.src, 'modules')
    groups = collections.OrderedDict()
    for name in sorted(os.listdir(mdir)):
        if MODULES_GLOB.match(name):
            stem = re.sub(r'(_[a-z])?\.[CH]$', '', name)
            groups.setdefault(stem, []).append(name)
    for stem, names in groups.items():
        parts = []
        for name in names:
            with open(os.path.join(mdir, name), encoding='utf-8', errors='surrogateescape') as f:
                parts.append((name, f.read()))
        if len(parts) == 1 and not re.search(r'_[a-z]\.[CH]$', names[0]):
            t, out = convert_file('modules', names[0], parts[0][1], 'modules/' + names[0], opts)
        else:
            t, out = convert_module_group(stem, parts, mdir, opts)
        write(os.path.join(root, 'modules', stem + '.cpp'), out)
        results.append(summarize(t, 'modules', ', '.join(names)))

    # remove stale outputs of ours
    for dp, dn, fn in os.walk(root):
        for f in fn:
            p = os.path.abspath(os.path.join(dp, f))
            if p in produced or not p.endswith('.cpp'):
                continue
            with open(p, encoding='utf-8', errors='surrogateescape') as fh:
                if MARKER in fh.readline():
                    os.remove(p)

    write_report(opts.report, results, opts)
    json_path = os.path.splitext(opts.report)[0] + '.json'
    with open(json_path, 'w') as f:
        json.dump(results, f, indent=1)
    tests = [r for r in results if r['kind'] != 'aux']
    c = collections.Counter(r['status'] for r in tests)
    print('files: %d tests (+%d aux) automatic=%d caveats=%d manual=%d' % (
        len(tests), len(results) - len(tests), c['automatic'], c['caveats'], c['manual']))


def summarize(t, sub, name):
    status = 'manual' if t.manual else ('caveats' if t.caveats else 'automatic')
    return {'dir': sub, 'name': name, 'status': status, 'manual': list(dict.fromkeys(t.manual)),
            'caveats': list(dict.fromkeys(t.caveats)), 'notes': list(dict.fromkeys(t.notes)),
            'dstats': {'%s => %s' % k: v for k, v in t.dstats.items()},
            'includes': t.includes, 'flags': getattr(t, 'flags', []), 'kind': t.kind}


def reason_class(r):
    r = re.sub(r'^[^:]*\.C: ', '', r)
    r = re.sub(r' \(line \d+\)', '', r)
    r = re.sub(r'line \d+', 'line N', r)
    r = re.sub(r'"[^"]*"', '"..."', r)
    r = re.sub(r'target line \d+', 'target line N', r)
    return r


def write_report(path, results, opts):
    tests = [r for r in results if r['kind'] != 'aux']
    lines = ['# dg2lit summary', '']
    lines.append('| dir | files | automatic | with caveats | manual |')
    lines.append('|---|---|---|---|---|')
    tot = collections.Counter()
    for sub in SUBDIRS + ['modules']:
        rs = [r for r in tests if r['dir'] == sub]
        c = collections.Counter(r['status'] for r in rs)
        tot.update(c)
        tot['n'] += len(rs)
        lines.append('| %s | %d | %d | %d | %d |' % (sub, len(rs), c['automatic'], c['caveats'], c['manual']))
    lines.append('| total | %d | %d | %d | %d |' % (tot['n'], tot['automatic'], tot['caveats'], tot['manual']))
    lines.append('')
    kinds = collections.Counter(r['kind'] for r in tests)
    lines.append('Kinds: ' + ', '.join('%s %d' % kv for kv in sorted(kinds.items())))
    aux = [r for r in results if r['kind'] == 'aux']
    if aux:
        lines.append('Unused auxiliary files: ' + ', '.join('%s/%s' % (r['dir'], r['name']) for r in aux))
    lines += ['', '## Directives', '', '| directive => mapping | count |', '|---|---|']
    ds = collections.Counter()
    for r in tests:
        ds.update(r['dstats'])
    for k, v in sorted(ds.items()):
        lines.append('| %s | %d |' % (k.replace('|', '\\|'), v))
    lines += ['', '## Manual by reason', '']
    mr = collections.Counter()
    for r in tests:
        for m in set(reason_class(x) for x in r['manual']):
            mr[m] += 1
    for k, v in sorted(mr.items(), key=lambda kv: (-kv[1], kv[0])):
        lines.append('- %d: %s' % (v, k))
    lines += ['', '## Caveats by kind', '']
    cr = collections.Counter()
    for r in tests:
        for m in set(reason_class(x) for x in r['caveats']):
            cr[m] += 1
    for k, v in sorted(cr.items(), key=lambda kv: (-kv[1], kv[0])):
        lines.append('- %d: %s' % (v, k))
    lines += ['', '## Notes by kind', '']
    nr = collections.Counter()
    for r in tests:
        for m in set(reason_class(x) for x in r['notes']):
            nr[m] += 1
    for k, v in sorted(nr.items(), key=lambda kv: (-kv[1], kv[0])):
        lines.append('- %d: %s' % (v, k))
    lines += ['', '## Headers', '']
    hc = collections.Counter()
    for r in tests:
        for h in set(r['includes']):
            hc[h] += 1
    for k, v in sorted(hc.items(), key=lambda kv: (-kv[1], kv[0])):
        lines.append('- %s: %d files' % (k, v))
    lines += ['', '## Flags on RUN lines', '']
    fc = collections.Counter()
    for r in tests:
        for f in set(r['flags']):
            fc[f] += 1
    for k, v in sorted(fc.items(), key=lambda kv: (-kv[1], kv[0])):
        lines.append('- `%s`: %d files' % (k, v))
    lines += ['', '## Manual files', '']
    for r in tests:
        if r['status'] == 'manual':
            lines.append('- %s/%s: %s' % (r['dir'], r['name'], '; '.join(r['manual'])))
    lines += ['', '## Files with caveats', '']
    for r in tests:
        if r['status'] == 'caveats':
            lines.append('- %s/%s: %s' % (r['dir'], r['name'], '; '.join(r['caveats'])))
    with open(path, 'w') as f:
        f.write('\n'.join(lines) + '\n')


if __name__ == '__main__':
    main()
