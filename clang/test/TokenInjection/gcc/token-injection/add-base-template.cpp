// Converted from gcc/testsuite/g++.dg/token-injection/add-base-template.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support %s -o %t
// RUN: %t
// add_base in a member consteval block of a class template: evaluated per specialization, so the base may depend on the template arguments and differ between specializations; members of the template name the added base through this-> (as for a dependent base); clang: so do members injected from the block (archive behavior-restrictive.md 3a.1 by default: the argument of add_base depends on a template parameter); initializers and virtual bases per specialization

#include <meta>
using namespace std::meta;

constexpr auto ctx = access_context::unchecked();

struct E1 { int e = 1; };
struct E2 { int e = 2; virtual int v() { return 20; } };
struct Counted { int n; Counted(int x) : n(x) { } };

template <class T, class Extra>
struct Box {
  T value{};
  consteval {
    add_base(^^Box, ^^Extra);
    if (is_polymorphic_type(^^Extra))
      add_base(^^Box, ^^Counted, ^^{ (sizeof(T)) });
    queue_injection(^^{ int injected() const { return this->e; } });
  }
  Box() { }
  int extra() const { return this->e; }
};

static_assert(bases_of(^^Box<int, E1>, ctx).size() == 1);
static_assert(type_of(bases_of(^^Box<int, E1>, ctx)[0]) == ^^E1);
static_assert(bases_of(^^Box<char, E2>, ctx).size() == 2);
static_assert(std::is_polymorphic_v<Box<char, E2>>);
static_assert(!std::is_polymorphic_v<Box<int, E1>>);

// The base is the template argument itself (a mixin).
template <class Base>
struct Mixin {
  consteval { add_base(^^Mixin, define_base(^^Base, {.is_virtual = true})); }
  int twice() const { return 2 * this->e; }
};
static_assert(is_virtual(bases_of(^^Mixin<E1>, ctx)[0]));

int main() {
  Box<int, E1> a;
  if (a.extra() != 1 || a.injected() != 1)
    __builtin_abort();
  E1 &ea = a;
  if (&ea.e != &a.e)
    __builtin_abort();

  Box<char, E2> b;
  E2 &eb = b;
  if (b.extra() != 2 || eb.v() != 20 || b.n != 1)
    __builtin_abort();

  Mixin<E2> m;
  if (m.twice() != 4)
    __builtin_abort();
}
