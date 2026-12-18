// Every gtl header and <meta> compile for a target that lacks a type the
// host has: _Float16 on wasm32 (FIX-GTL-FLOAT16-TARGET: gtl/tokens used it
// unguarded; "_Float16 is not supported on this target"), __int128 on i686
// and armv7 (FIX-META-INT128-32BIT: <meta>'s wire and gtl/text compute in
// unsigned _BitInt(128) there). values.cpp checks that they compute the same
// there: wire round trips and gtl's shortest float text, constant-evaluated. Such a target has
// no sysroot here, so the host's C++ library and C library headers are used
// (the host driver's include search list): the check is of the gtl and
// <meta> code, not of the library. glibc's headers take a non-x86_64 target
// for a 32-bit x86 one and include gnu/stubs-32.h, which Inputs supplies.
// REQUIRES: cxx-stdlib, system-linux
// RUN: rm -rf %t && split-file %s %t
// RUN: %python %t/check.py %clang "%{cxx-stdlib}" %S/../../lib/Headers/gtl %S/Inputs/glibc-32 %t wasm32-unknown-emscripten i686-linux-gnu armv7-linux-gnueabihf

//--- values.cpp
#include <meta>
#include <gtl/text>
#include <limits>
using std::meta::wire_data;
static_assert(wire_data(2.5).as<double>() == 2.5);
static_assert(wire_data(0.1f).as<float>() == 0.1f);
static_assert(wire_data(-1.5e300).as<double>() == -1.5e300);
static_assert(wire_data(std::numeric_limits<double>::denorm_min()).as<double>() ==
              std::numeric_limits<double>::denorm_min());
static_assert(wire_data(-7LL).as<long long>() == -7);
static_assert(wire_data(~0ULL).as<unsigned long long>() == ~0ULL);
static_assert(gtl::to_string(2.5) == "2.5");
static_assert(gtl::to_string(0.1) == "0.1");
static_assert(gtl::to_string(1e300) == "1e+300");
static_assert(gtl::to_string(-0.3f) == "-0.3");

//--- check.py
import os, subprocess, sys
clang, stdlib, gtl, stubs, tmp = sys.argv[1:6]
targets = ['x86_64-linux-gnu'] + sys.argv[6:]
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
sources = [src, os.path.join(tmp, 'values.cpp')]
for t, s in [(t, s) for t in targets for s in sources]:
    cmd = [clang, '--target=' + t] + flags + ['-fsyntax-only', '-nostdlibinc']
    for d in dirs + [stubs]:
        cmd += ['-isystem', d]
    r = subprocess.run(cmd + [s], capture_output=True, text=True)
    if r.returncode:
        failed = True
        print(f'{t} {os.path.basename(s)}:\n{r.stderr}')
sys.exit(failed)
