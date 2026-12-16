// recon/spec/behavior.md 4.3: in a template, a native call that depends on
// no template parameter and is evaluated where the template is defined is
// evaluated only there; every instantiation uses its value. A default member
// initializer is evaluated for each object. ct::next() counts its calls;
// count() is the number so far (it ran 1, 2 or 3 times by the place).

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
// RUN:   -fsyntax-only -Xclang -verify main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-calls=isolated -fnative-module-file=ct.pcm \
// RUN:   -fnative-macro-lib=./libct%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp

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
@nc consteval int count();
} // namespace ct

// Each template is instantiated for int and long; each place calls once.
template <class T> struct Member { static constexpr int v = ct::next(); };
static_assert(Member<int>::v == Member<long>::v);
static_assert(ct::count() == 1);

template <class T> constexpr int Var = ct::next();
static_assert(Var<int> == Var<long>);
static_assert(ct::count() == 2);

template <class T> struct Assert { static_assert(ct::next() > 0); };
template struct Assert<int>;
template struct Assert<long>;
static_assert(ct::count() == 3);

// An enumeration is not evaluated where it is defined: its first
// instantiation evaluates the call, the others use the value.
template <class T> struct Enum { enum { E = ct::next() }; };
static_assert(int(Enum<int>::E) == int(Enum<long>::E));
static_assert(ct::count() == 4);

// Not constexpr: in an immediate-escalating function the call is only tried
// at the definition and runs with each evaluation of the function (4.3).
template <class T> int body() { return ct::next(); }
template int body<int>();
template int body<long>();
template <class T> constexpr int local() {
  constexpr int x = ct::next();
  return x;
}
template <class T> constexpr int cond() {
  if constexpr (ct::next() > 0)
    return 1;
  else
    return 0;
}
static_assert(local<int>() == local<long>());
static_assert(cond<int>() == cond<long>());
static_assert(ct::count() == 7);

// Never instantiated: evaluated at the definition all the same.
template <class T> struct Unused { static constexpr int v = ct::next(); };
static_assert(ct::count() == 8);

// A default member initializer: for each object.
template <class T> struct Init { int m = ct::next(); };
constexpr Init<int> a{}, b{};
static_assert(a.m != b.m);
static_assert(ct::count() == 10);
// expected-no-diagnostics
