// recon/spec/behavior.md 4.3 across modules: a native call in a template that
// depends on no template parameter runs where the template is defined, and
// every instantiation uses its value, an importer's too. The module file
// keeps the values (ConstantExpr::isNativeTemplateValue; an enumerator's,
// computed by its first instantiation, in record NATIVE_TEMPLATE_ENUMERATORS).
// ct::count() is the number of calls in this compile: the importer runs none.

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
// RUN:   --precompile t.cppm -o t.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-calls=in-process -fnative-module-file=ct.pcm \
// RUN:   -fnative-macro-lib=./libct%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fmodule-file=t=t.pcm -fsyntax-only -Xclang -verify main.cpp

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

//--- t.cppm
module;
#include <meta>
export module t;

consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}

export namespace ct {
@nc consteval int next();
@nc consteval int count();
} // namespace ct

// Evaluated at the definition, in this order: 1, 2, 3, 4.
export template <class T> struct Member { static constexpr int v = ct::next(); };
export template <class T> constexpr int Var = ct::next();
export template <class T> struct Assert { static_assert(ct::next() == 3); };
// The initializer is not the call itself.
export template <class T> struct Plus { static constexpr int v = ct::next() + 100; };
// An enumeration is not evaluated at the definition: its first
// instantiation, here, evaluates the call (5).
export template <class T> struct Enum { enum { E = ct::next() }; };
static_assert(Member<int>::v == 1);
static_assert(int(Enum<int>::E) == 5);

//--- main.cpp
import t;

static_assert(Member<long>::v == 1);
static_assert(Var<long> == 2);
template struct Assert<long>;
static_assert(Plus<long>::v == 104);
static_assert(int(Enum<long>::E) == 5);
static_assert(ct::count() == 0);
// expected-no-diagnostics
