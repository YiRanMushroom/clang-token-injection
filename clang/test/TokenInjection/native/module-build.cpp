// recon/spec/behavior.md 4.5: `native import m;` imports the native version of
// the program's module m, which the compiler builds natively itself from the
// module sources of the program (-fnative-module-sources=, a list written by
// the gcpp CMake package), with the modules it imports (native versions for
// `native import`, target versions for a plain `import` in native code); a
// native call then runs its code. Kept in -fnative-cache-path=.

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-sources=sources.txt -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
// The second compilation finds everything in the cache: nothing is compiled.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-sources=sources.txt -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp -Rnative-source 2>&1 \
// RUN:   | FileCheck %s --check-prefix=CACHED --allow-empty
// CACHED-NOT: compiling
// Errors at the import.
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-sources=sources.txt -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only errors.cpp 2>&1 | FileCheck %s --check-prefix=ERR
// ERR: errors.cpp:1:{{[0-9]+}}: error: 'native import nosuch': 'nosuch' is not a module of the program
// ERR: errors.cpp:2:{{[0-9]+}}: error: 'native import plain': module 'plain' has no native version; it has only a target version
// The native build fails: its errors, at the import.
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-sources=sources.txt -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only broken.cpp 2>&1 | FileCheck %s --check-prefix=BROKEN
// BROKEN: broken.cpp:1:{{[0-9]+}}: error: the native source '{{.*}}bad.cppm' does not compile
// BROKEN: note: the native compiler said: {{.*}}bad.cppm:2:25: error: use of undeclared identifier 'oops'

//--- sources.txt
tgtonly.cppm
text.cppm
text_impl.cpp
util.cppm
plain.cppm
bad.cppm

//--- util.cppm
// Both versions; the native build defines __GCPP_NATIVE__.
export native target module util;
export int twice(int x) {
#ifdef __GCPP_NATIVE__
  return 2 * x;
#else
  return -1;
#endif
}

//--- text.cppm
// Native only: never compiled for the program. The program calls
// doubled_size natively (@gtl::native_eval); helper is defined in an
// implementation unit, which is built too.
native module;
#include <meta>
#include <string>
#include <gtl/native>
export native module text;
native import util;
int helper(std::string s);
@gtl::native_eval export int doubled_size(std::string s) {
  return twice(helper(s));
}

//--- text_impl.cpp
native module;
#include <string>
native module text;
// In native code, a plain import is the target version of the program's
// module, compiled for the machine that compiles.
import tgtonly;
int helper(std::string s) { return int(s.size()) + base() - 3; }

//--- tgtonly.cppm
// Target only (the default).
export module tgtonly;
export int base() {
#ifdef __GCPP_NATIVE__
  return -100;
#else
  return 3;
#endif
}

//--- plain.cppm
export module plain;
export int p();

//--- bad.cppm
export native module bad;
export int f() { return oops; }

//--- main.cpp
// expected-no-diagnostics
#include <meta>
#include <string>
native import text;
static_assert(doubled_size("abcd") == 8);

//--- errors.cpp
native import nosuch;
native import plain;

//--- broken.cpp
native import bad;
