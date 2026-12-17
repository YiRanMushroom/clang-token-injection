// recon/spec/behavior.md 4.1: a native call that fails says what of the
// native side is out of date: a native module file built before one of its
// sources changed (an editor sees the sources as they are now, the native
// side as last built), or a module whose native module file was not given.

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// The native side, built from the first version of cnt.cppm.
// RUN: cp cnt-v1.cppm cnt.cppm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -Xclang -fgcpp-native-build --precompile cnt.cppm -o cnt-native.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c cnt-native.pcm -o cnt-native.o
// RUN: %clangxx %{cxx-stdlib} -shared cnt-native.o -o libcnt%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -Xclang -fgcpp-native-build --precompile other.cppm -o other-native.pcm
// The source changes (a parameter more); the program's version is built again,
// the native side is not.
// RUN: cp cnt-v2.cppm cnt.cppm && touch -d "+1 hour" cnt.cppm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile cnt.cppm -o cnt.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fmodule-file=cnt=cnt.pcm -fnative-module-file=cnt-native.pcm \
// RUN:   -fnative-macro-lib=./libcnt%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify=stale -Xclang -verify-ignore-unexpected=note main.cpp
// Only the native module file of another module is given.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fmodule-file=cnt=cnt.pcm -fnative-module-file=other-native.pcm \
// RUN:   -fnative-macro-lib=./libcnt%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify=none -Xclang -verify-ignore-unexpected=note main.cpp
// The program is compiled in another language mode than its native module file
// (4.5: native code takes the program's): both modes are named.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -Xclang -fgcpp-native-build --precompile cnt.cppm -o cnt2-native.pcm
// RUN: %clang %{cxx-stdlib} -std=gnu++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile cnt.cppm -o cnt-gnu.pcm
// RUN: %clang %{cxx-stdlib} -std=gnu++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fmodule-file=cnt=cnt-gnu.pcm -fnative-module-file=cnt2-native.pcm \
// RUN:   -fnative-macro-lib=./libcnt%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify=mode -Xclang -verify-ignore-unexpected=note main.cpp

//--- cnt-v1.cppm
native target module;
#include <gtl/native>
export target native module cnt;
namespace cnt {
@gtl::native_eval export int add(int a) { return a + 1; }
}

//--- cnt-v2.cppm
native target module;
#include <gtl/native>
export target native module cnt;
namespace cnt {
@gtl::native_eval export int add(int a, int b) { return a + b; }
}

//--- other.cppm
native target module;
export target native module other;
export int other_one() { return 1; }

//--- main.cpp
import cnt;
static_assert(cnt::add(1, 2) == 3);
// stale-error@-1 {{the native code generated for 'cnt::add' does not compile}}
// stale-note-re@-2 {{the native module file 'cnt-native.pcm' is out of date: '{{.*}}cnt.cppm' changed since it was built; build the project to update it}}
// stale-error@-3 {{static assertion expression is not an integral constant expression}}
// none-error@-4 {{the native code generated for 'cnt::add' does not compile}}
// none-note@-5 {{no native module file of module 'cnt' was given (-fnative-module-file=, -fnative-module-dir=); build the project to make it}}
// none-error@-6 {{static assertion expression is not an integral constant expression}}
// mode-error@-7 {{the native module file 'cnt2-native.pcm' (-fnative-module-file=) was built with -std=c++2c, and this compilation uses -std=gnu++2c; build it with -std=gnu++2c}}
// mode-error@-8 {{static assertion expression is not an integral constant expression}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: cp cnt-v1.cppm cnt.cppm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -Xclang -fgcpp-native-build --precompile cnt.cppm -o cnt-native.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c cnt-native.pcm -o cnt-native.o
// RUN: %clangxx %{cxx-stdlib} -shared cnt-native.o -o libcnt%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -Xclang -fgcpp-native-build --precompile other.cppm -o other-native.pcm
// RUN: cp cnt-v2.cppm cnt.cppm && touch -d "+1 hour" cnt.cppm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile cnt.cppm -o cnt.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fmodule-file=cnt=cnt.pcm -fnative-module-file=cnt-native.pcm \
// RUN:   -fnative-macro-lib=./libcnt%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify=stale -Xclang -verify-ignore-unexpected=note main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fmodule-file=cnt=cnt.pcm -fnative-module-file=other-native.pcm \
// RUN:   -fnative-macro-lib=./libcnt%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify=none -Xclang -verify-ignore-unexpected=note main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -Xclang -fgcpp-native-build --precompile cnt.cppm -o cnt2-native.pcm
// RUN: %clang %{cxx-stdlib} -std=gnu++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile cnt.cppm -o cnt-gnu.pcm
// RUN: %clang %{cxx-stdlib} -std=gnu++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fmodule-file=cnt=cnt-gnu.pcm -fnative-module-file=cnt2-native.pcm \
// RUN:   -fnative-macro-lib=./libcnt%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify=mode -Xclang -verify-ignore-unexpected=note main.cpp
