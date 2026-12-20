// recon/spec/behavior.md 4.3, the function-body case (the spec's g/f
// example): in a function template that is not constexpr, the call is a
// constant where it is written and runs once, at the definition: g<int>(),
// g<int>() and g<long>() are 1 1 1. A constexpr function template escalates
// to consteval (P2564; the check at the definition is a tried evaluation,
// which runs no native call), so each evaluation of f runs its body: 2 3.
// A constexpr function that is not a template escalates the same way (6a): k
// gives 4 5.
// ct::next() counts its calls.

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile ct.cppm -o ct.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c ct.pcm -o ct.o
// RUN: %clangxx %{cxx-stdlib} -shared ct.o -o libct%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-calls=in-process -fnative-module-file=ct.pcm \
// RUN:   -fnative-macro-lib=./libct%pluginext -fnative-cache-path=%t/cache \
// RUN:   -S -emit-llvm main.cpp -o in-process.ll
// RUN: FileCheck %s --check-prefix=GINT < in-process.ll
// RUN: FileCheck %s --check-prefix=GLONG < in-process.ll
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-calls=isolated -fnative-module-file=ct.pcm \
// RUN:   -fnative-macro-lib=./libct%pluginext -fnative-cache-path=%t/cache \
// RUN:   -S -emit-llvm main.cpp -o isolated.ll
// RUN: FileCheck %s --check-prefix=GINT < isolated.ll
// RUN: FileCheck %s --check-prefix=GLONG < isolated.ll

// GINT-LABEL: define {{.*}} i32 @_Z1gIiEiv()
// GINT: ret i32 1
// GLONG-LABEL: define {{.*}} i32 @_Z1gIlEiv()
// GLONG: ret i32 1

//--- ct.cppm
module;
#include <meta>
export module ct;

consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}

static int N = 0;
export namespace ct {
@impl int next() { return ++N; }
@impl int count() { return N; }
} // namespace ct

//--- main.cpp
#include <meta>

consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}

namespace ct {
@nc consteval int next();
} // namespace ct

template <class T> int g() { return ct::next(); }
template <class T> constexpr int f() { return ct::next(); }
int x1 = g<int>(), x2 = g<int>(), x3 = g<long>();
constexpr int y1 = f<int>(), y2 = f<int>();
static_assert(y1 == 2 && y2 == 3);
constexpr int k() { return ct::next(); }
constexpr int z1 = k(), z2 = k();
static_assert(z1 == 4 && z2 == 5);
