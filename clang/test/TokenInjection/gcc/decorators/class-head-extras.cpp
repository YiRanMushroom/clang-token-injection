// Converted from gcc/testsuite/g++.dg/decorators/class-head-extras.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// X2 decorators — a decorated class keeps its whole written declaration (base-clause, final, attributes, alignas, declarators after the `}`); the decorator runs on the open class and sees its bases (open-entity design; dropping the declarators is in class-head-extras-needs-remove.C)

#include <meta>
#include <type_traits>

using namespace std::meta;

consteval decorator_result same(info) { return keep(); }

struct Base { int b = 1; };

@same struct D : Base { int d; };
static_assert(std::is_base_of_v<Base, D>);
static_assert(sizeof(D) == 2 * sizeof(int));

// The open class has its bases; the decorator sees them.
consteval decorator_result count_bases(info cls) {
  auto n = bases_of(cls, access_context::unchecked()).size();
  return add_members(^^{ static constexpr int bases = \(std::meta::reflect_constant(n)); });
}
struct Other {};
@count_bases struct Two : Base, Other { };
static_assert(Two::bases == 2 and std::is_base_of_v<Other, Two>);

// The written body can use base members.
@same struct G : Base { int copy = b; };
static_assert(G{}.copy == 1);

@same struct Fin final { int v; };
static_assert(std::is_final_v<Fin>);
@same struct alignas(16) Al { int v; };
static_assert(alignof(Al) == 16);
@same struct [[nodiscard]] Attr { int v; };

// A declarator after the `}` declares an object of the class (one: a
// decorated declaration must declare a single entity).
@same struct V { int v; } v_obj;
V *v_ptr = &v_obj;
static_assert(std::is_same_v<decltype(v_obj), V>);
@count_bases struct W : Base { } w_obj;
static_assert(std::is_same_v<decltype(w_obj), W> and W::bases == 1);
