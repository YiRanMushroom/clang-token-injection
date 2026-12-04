// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -emit-llvm -o /dev/null \
// RUN:   -Wno-unused-value -verify %s
//
// Ported from GCC g++.dg/reflect/init12.C (P4101 consteval-only values): the
// dg- directives are replaced by -verify expectations of Clang's diagnostics,
// which are on the lines of GCC's.
// expected-no-diagnostics



// Test consteval-only type smuggling.

using info = decltype(^^int);

template<typename T>
constexpr const void *
foo (const T *__location)
{
  const void *__loc = __location;
  return __loc;
}

template<typename T>
constexpr const void *
bar (const T *__location)
{
  const void *__loc = __location;
  return __loc;
}

void
g ()
{
  constexpr static auto r = ^^int;
  constexpr auto x = foo<info>(&r);
  constexpr auto y = bar<info>(nullptr);
}
