// recon/spec/behavior.md 3.7, example 1: a macro call in a template is expanded where the template is defined; nothing waits.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;
using seq = token_sequence;

struct Pt { int v; };
@std::meta::macro
consteval seq decl_from(seq r, seq name) { return ^^{ int \(name) = (\(r)).v; }; }

template <class T>
constexpr int g(T t) {     // changed for the check: constexpr
  t.decl_from!(k);         // expanded here:  int k = (t).v;   (ordinary template code)
  return k;                // OK: k is declared
}
constexpr int r = g(Pt{4});          // 4
static_assert(r == 4);

// Added: typ! and field! take raw tokens.
consteval seq typ_impl(seq, seq a) { return ^^{ const \(a) }; }
consteval typ!(...) = typ_impl;
consteval seq field_impl(seq, seq a) { return ^^{ \(a) field = 7; }; }
consteval field!(...) = field_impl;

template <class T> struct S {
  static typ!(T) x;          // expanded here (typ! and field! take raw tokens)
  field!(T)
  int f();
};
template <class T> int S<T>::f() { return 1; }     // OK: f is known

static_assert(__is_same(decltype(S<int>::x), const int));
static_assert(__is_same(decltype(S<long>::field), long) && S<long>{}.field == 7);
int use_f = S<int>{}.f();
