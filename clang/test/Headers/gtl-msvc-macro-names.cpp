// No identifier of gtl, <meta> (cxx/meta, cxx/__meta) or gcpp (std.all) that
// begins with _ is a name the MSVC or Windows SDK headers #define: on the
// MSVC target <windows.h> may come before them, and a macro of the same name
// breaks them (t217: __in; t225: __out, __bound; t232: __in_range, a
// function-like SAL macro of sal.h). Inputs/msvc-sdk-macro-names.txt has every
// name #defined in MSVC 14.50 include/ and Windows SDK 10.0.26100 shared/ and
// ucrt/ (8227 names), so a new clash fails here on every host. The names below
// are used on purpose, to test for the platform or a feature.
// RUN: rm -rf %t && split-file %s %t
// RUN: %python %t/check.py %S/../../lib/Headers %S/Inputs/msvc-sdk-macro-names.txt

//--- check.py
import os, re, sys
headers, names = sys.argv[1], sys.argv[2]
macros = set(open(names).read().split())
used_on_purpose = {'_WIN32', '_MSVC_STL_VERSION', '__cdecl', '__has_include'}
ident = re.compile(r'\b_[A-Za-z0-9_]*')
bad = []
for sub in ['gtl', 'cxx/meta', 'cxx/__meta', 'gcpp']:
    path = os.path.join(headers, sub)
    files = [path] if os.path.isfile(path) else sorted(
        os.path.join(r, f) for r, _, fs in os.walk(path) for f in fs)
    for fn in files:
        with open(fn, encoding='utf-8', errors='replace') as f:
            for n, line in enumerate(f, 1):
                for m in ident.findall(line):
                    if (m in macros and m not in used_on_purpose and
                            not m.startswith('__cpp_lib_')):
                        bad.append(f'{os.path.relpath(fn, headers)}:{n}: {m}')
for b in bad:
    print(b)
sys.exit(1 if bad else 0)
