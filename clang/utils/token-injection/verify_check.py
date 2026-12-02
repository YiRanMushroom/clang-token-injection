#!/usr/bin/env python3
"""verify_check.py ROOT: mechanical checks of dg2lit.py output.

- every expected-* directive in a comment parses with Clang's -verify grammar
  (clang/lib/Frontend/VerifyDiagnosticConsumer.cpp, ParseDirective): kind, -re, @loc, count, {{...}} with
  the SearchClosingBrace nesting rule, -re texts contain {{...}};
- relative/absolute target lines lie inside the file (for split-file tests: inside the part);
- expected-no-diagnostics is not mixed with other directives; a -verify RUN has some directive;
- the regex Clang builds from each -re directive compiles (Python re after POSIX-class translation, and
  all of them together with llvm's regex engine via FileCheck CHECK-NOT lines on empty input);
- FileCheck check lines of run tests parse (FileCheck on empty input must fail only with
  'expected string not found').
"""
import os
import re
import subprocess
import sys
import tempfile

FILECHECK = '/usr/lib/llvm-20/bin/FileCheck'


def comments(text):
    """Yield (line_no, comment_text) for // and /* */ comments (simple C++ lexer)."""
    i, n, line = 0, len(text), 1
    while i < n:
        c = text[i]
        if c == '\n':
            line += 1
            i += 1
        elif text.startswith('//', i):
            j = text.find('\n', i)
            j = n if j < 0 else j
            yield line, text[i + 2:j]
            i = j
        elif text.startswith('/*', i):
            j = text.find('*/', i + 2)
            j = n if j < 0 else j
            body = text[i + 2:j]
            # Clang parses per comment; offsets are relative to the comment start, keep per-line
            for k, part in enumerate(body.split('\n')):
                yield line + k, part
            line += body.count('\n')
            i = j + 2
        elif c == '"' or c == "'":
            # raw strings
            if c == '"' and i > 0 and text[i - 1] == 'R':
                m = re.match(r'R"([^(]*)\(', text[i - 1:])
                if m:
                    end = text.find(')' + m.group(1) + '"', i)
                    line += text[i:end].count('\n')
                    i = end + len(m.group(1)) + 2
                    continue
            if c == "'" and i > 0 and (text[i - 1].isalnum()):   # digit separator
                i += 1
                continue
            j = i + 1
            while j < n and text[j] != c and text[j] != '\n':
                j += 2 if text[j] == '\\' else 1
            i = j + 1
        else:
            i += 1


def regex_escape(s):
    return ''.join('\\' + ch if ch in '()^$|*+?.[]\\{}' else ch for ch in s)


def clang_regex(text):
    out = ''
    s = text
    while s:
        if s.startswith('{{'):
            s = s[2:]
            k = s.find('}}')
            out += '(' + s[:k] + ')'
            s = s[k + 2:]
        else:
            k = s.find('{{')
            k = len(s) if k < 0 else k
            out += regex_escape(s[:k])
            s = s[k:]
    return out


def py_regex(ere):
    r = ere.replace('[[:<:]]', r'\b').replace('[[:>:]]', r'\b')
    r = r.replace('[:space:]', r'\s').replace('[:digit:]', r'\d').replace('[:alnum:]', 'a-zA-Z0-9')
    return r


def search_closing(s, p, ob, cb):
    depth = 1
    while p < len(s):
        if s.startswith(ob, p):
            depth += 1
            p += len(ob)
        elif s.startswith(cb, p):
            depth -= 1
            if depth == 0:
                return p
            p += len(cb)
        else:
            p += 1
    return -1


def parse_comment(c, line, nlines, errs, regexes, lo=1):
    count = 0
    nodiag = False
    for m in re.finditer(r'(?<![A-Za-z0-9_])expected-[A-Za-z0-9_-]*', c):
        tok = m.group(0)
        p = m.end()
        t = tok
        isre = t.endswith('-re')
        if isre:
            t = t[:-3]
        kind = None
        for k in ('-error', '-warning', '-remark', '-note', '-no-diagnostics'):
            if t.endswith(k):
                kind = k[1:]
                t = t[:-len(k)]
        if kind is None or t != 'expected':
            continue
        if kind == 'no-diagnostics':
            nodiag = True
            continue
        count += 1
        if p < len(c) and c[p] == '@':
            p += 1
            m2 = re.match(r'([+-])(\d+)', c[p:])
            if m2:
                off = int(m2.group(2)) * (1 if m2.group(1) == '+' else -1)
                if not (lo <= line + off <= nlines):
                    errs.append('line %d: target %+d out of range' % (line, off))
                p += len(m2.group(0))
            elif re.match(r'\d+', c[p:]):
                m2 = re.match(r'\d+', c[p:])
                if not (lo <= int(m2.group(0)) <= nlines):
                    errs.append('line %d: absolute target out of range' % line)
                p += len(m2.group(0))
            elif c.startswith('*:*', p):
                p += 3
            else:
                errs.append('line %d: bad @location %r' % (line, c[p:p + 10]))
                continue
        while p < len(c) and c[p] in ' \t':
            p += 1
        m2 = re.match(r'\d+(\+|-\d+)?|\+', c[p:])
        if m2:
            p += len(m2.group(0))
            while p < len(c) and c[p] in ' \t':
                p += 1
        if not c.startswith('{{', p):
            errs.append('line %d: missing {{ after %s' % (line, tok))
            continue
        ds = p
        p += 2
        cb = '}}'
        if not isre:
            while p < len(c) and c[p] == '{':
                cb += '}'
                p += 1
        ob = c[ds:p]
        cs = p
        e = search_closing(c, p, ob, cb)
        if e < 0:
            errs.append('line %d: missing %s' % (line, cb))
            continue
        text = c[cs:e].replace('\\n', '\n')
        if isre:
            if '{{' not in text:
                errs.append('line %d: -re without {{' % line)
                continue
            # every {{ needs a }}
            s = text
            while '{{' in s:
                k = s.find('{{')
                k2 = s.find('}}', k + 2)
                if k2 < 0:
                    errs.append('line %d: unbalanced {{ in regex text' % line)
                    break
                s = s[k2 + 2:]
            else:
                rx = clang_regex(text)
                try:
                    re.compile(py_regex(rx))
                except re.error as ex:
                    errs.append('line %d: regex %r: %s' % (line, rx, ex))
                regexes.append((line, rx))
    return count, nodiag


def check_part(name, text, errs, regexes, lo=1, hi=None):
    lines = text.split('\n')
    nlines = hi if hi else len(lines)
    total, nodiag = 0, False
    for ln, c in comments(text):
        if ln < lo:
            continue
        if hi and ln > hi:
            break
        k, nd = parse_comment(c, ln, nlines, errs, regexes, lo)
        total += k
        nodiag = nodiag or nd
    return total, nodiag


def main():
    root = sys.argv[1]
    nfiles = nerr = ndirs = 0
    regexes = []
    fc_files = []
    for dp, dn, fn in os.walk(root):
        if os.path.basename(dp) == 'Inputs':
            continue
        for f in sorted(fn):
            if not f.endswith('.cpp'):
                continue
            path = os.path.join(dp, f)
            text = open(path, encoding='utf-8', errors='surrogateescape').read()
            nfiles += 1
            errs = []
            rx = []
            if '//--- ' in text:
                # split-file: each part separately (with --leading-lines numbering)
                lines = text.split('\n')
                starts = [i + 1 for i, l in enumerate(lines) if l.startswith('//--- ')] + [len(lines) + 1]
                for a, b in zip(starts, starts[1:]):
                    t, nd = check_part(f, text, errs, rx, lo=a + 1, hi=b - 1)
                    if t and nd:
                        errs.append('part at line %d: expected-no-diagnostics mixed with directives' % a)
                    ndirs += t
            else:
                t, nd = check_part(f, text, errs, rx)
                ndirs += t
                if t and nd:
                    errs.append('expected-no-diagnostics mixed with directives')
                if re.search(r'RUN:.*-verify', text) and not t and not nd:
                    errs.append('-verify RUN without any directive')
            if 'RUN:' not in text:
                errs.append('no RUN line')
            regexes += [(path, l, r) for l, r in rx]
            if re.search(r'^// CHECK', text, re.M):
                fc_files.append(path)
            for e in errs:
                print('%s: %s' % (path, e))
            nerr += len(errs)
    # llvm regex validation in one FileCheck run
    bad_llvm = 0
    with tempfile.NamedTemporaryFile('w', suffix='.chk', delete=False) as tf:
        for _, _, r in regexes:
            tf.write('CHECK-NOT: {{%s}}\n' % r)
        chk = tf.name
    p = subprocess.run([FILECHECK, chk, '--input-file=/dev/null', '--allow-empty'], capture_output=True, text=True)
    if p.returncode != 0:
        bad_llvm += 1
        print('llvm regex validation failed:\n' + p.stderr[:3000])
    os.unlink(chk)
    # FileCheck patterns of run tests
    bad_fc = 0
    for path in fc_files:
        p = subprocess.run([FILECHECK, path, '--input-file=/dev/null', '--allow-empty', '--dump-input=never'],
                           capture_output=True, text=True)
        errs = [l for l in p.stderr.split('\n') if 'error:' in l]
        if not errs or any('expected string not found' not in l for l in errs):
            bad_fc += 1
            print('%s: FileCheck parse problem:\n%s' % (path, p.stderr[:1500]))
    print('checked %d files, %d directives, %d regex directives, %d FileCheck files; '
          '%d directive errors, llvm-regex failures %d, FileCheck failures %d' %
          (nfiles, ndirs, len(regexes), len(fc_files), nerr, bad_llvm, bad_fc))
    return 1 if (nerr or bad_llvm or bad_fc) else 0


if __name__ == '__main__':
    sys.exit(main())
