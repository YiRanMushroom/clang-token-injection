// Every gtl header and <meta> compile for a target that lacks a type the
// host has: _Float16 on wasm32 (FIX-GTL-FLOAT16-TARGET: gtl/tokens used it
// unguarded; "_Float16 is not supported on this target"). Such a target has
// no sysroot here, so the host's C++ library and C library headers are used
// (the host driver's include search list): the check is of the gtl and
// <meta> code, not of the library. glibc's headers take a non-x86_64 target
// for a 32-bit x86 one and include gnu/stubs-32.h, which Inputs supplies.
// REQUIRES: cxx-stdlib, system-linux
// RUN: rm -rf %t && split-file %s %t
// RUN: %python %t/check.py %clang "%{cxx-stdlib}" %S/../../lib/Headers/gtl %S/Inputs/glibc-32 %t wasm32-unknown-emscripten

//--- check.py
import os, subprocess, sys
clang, stdlib, gtl, stubs, tmp = sys.argv[1:6]
targets = sys.argv[6:]
flags = ['-std=c++26', '-freflection', '-ftoken-injection', '-fdecorators']
# The host driver's #include <...> directories.
v = subprocess.run([clang] + stdlib.split() + flags + ['-x', 'c++', '-E', '-v', os.devnull],
                   capture_output=True, text=True).stderr.splitlines()
dirs = v[v.index('#include <...> search starts here:') + 1:v.index('End of search list.')]
dirs = [d.strip() for d in dirs]
src = os.path.join(tmp, 'all.cpp')
with open(src, 'w') as f:
    for h in sorted(os.listdir(gtl)):
        if os.path.isfile(os.path.join(gtl, h)):
            f.write(f'#include <gtl/{h}>\n')
    f.write('#include <meta>\n')
failed = False
for t in targets:
    cmd = [clang, '--target=' + t] + flags + ['-fsyntax-only', '-nostdlibinc']
    for d in dirs + [stubs]:
        cmd += ['-isystem', d]
    r = subprocess.run(cmd + [src], capture_output=True, text=True)
    if r.returncode:
        failed = True
        print(f'{t}:\n{r.stderr}')
sys.exit(failed)
