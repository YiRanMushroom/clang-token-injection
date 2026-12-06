// Converted from gcc/testsuite/g++.dg/decorators/adv-complete-add-ok.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Adversarial round 1, rule 9: what may be added to a complete class,
// among it the first conversion function.

#include <meta>
#include <type_traits>
using namespace std::meta;

consteval void add_all(info c) {
  queue_injection(c, ^^{
      constexpr operator int() const { return 7; }
      int plain() const { return 1; }
      static int counter;
      static constexpr int sc = 3;
      struct Nested { int n = 4; };
      enum Color { red = 5 };
      using Alias = long;
      template <class T> T tmpl(T t) const { return t; }
      static int sfn() { return 6; }
      \(id(identifier_of(c)))& operator=(int) { return *this; }
    });
}
consteval decorator_result fin(info) { return on_finalize(^^add_all); }
@fin struct T { int v = 0; };
int T::counter = 2;

static_assert(std::is_convertible_v<T, int>);
static_assert(std::is_same_v<T::Alias, long>);

int main() {
  T t;
  int i = t;
  t = 3;
  if (i != 7 || t.plain() != 1 || T::counter != 2 || T::sc != 3
      || T::Nested{}.n != 4 || T::red != 5 || t.tmpl(8) != 8 || T::sfn() != 6)
    __builtin_abort ();
}
