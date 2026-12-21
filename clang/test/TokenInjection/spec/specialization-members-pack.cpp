// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Members for a variadic class template. A consteval block of the template
// runs at its definition, so what it injects is template code and names the
// pack. Members a decorator adds to a specialization while it is open are
// read as template code of the class with the arguments known: they name the
// pack, the class's members (also those added before) and its member types.
// Naming the pack in members added to a complete specialization is not
// implemented yet.
#include <meta>
#include <tuple>
using namespace std::meta;

template <class... Ts> struct B {
  consteval { queue_injection(^^{ static constexpr int m = (int(sizeof(Ts)) + ... + 0); }); }
};
static_assert(B<int, char>::m == 5 && B<>::m == 0);

// A fold in a static member function.
consteval decorator_result add_size(info) {
  return add_members(^^{ static constexpr int f() { return (int(sizeof(Ts)) + ... + 0); } });
}
template <class... Ts> @add_size struct C {};
static_assert(C<int, char>::f() == 5 && C<>::f() == 0);

// Data members, one of a type made from the pack, with an initializer that
// names a member of the class.
consteval decorator_result add_tuple(info) {
  return add_members(^^{
    std::tuple<Ts...> elems;
    int n = sizeof...(Ts) + base;
    static constexpr int count = sizeof...(Ts);
  });
}
template <class... Ts> @add_tuple struct D { int base = 10; };
static_assert(D<int, long, char>::count == 3);
static_assert(sizeof(D<int, long>) >= sizeof(std::tuple<int, long>) + 2 * sizeof(int));
constexpr int dn() { D<int, long> d; return d.n; }
static_assert(dn() == 12);

// A member function that uses a member of the class.
consteval decorator_result add_total(info) {
  return add_members(^^{ constexpr int total() const { return base + int(sizeof...(Ts)); } });
}
template <class... Ts> @add_total struct E { int base = 1; };
static_assert(E<int, int, int>{}.total() == 4);

// A non-type pack.
consteval decorator_result add_sum(info) {
  return add_members(^^{ static constexpr int sum = (Ns + ... + 0); });
}
template <int... Ns> @add_sum struct F {};
static_assert(F<1, 2, 3>::sum == 6);

// A member type of the class.
consteval decorator_result add_first(info) {
  return add_members(^^{ constexpr value_type first() const { return value_type(sizeof...(Ts)); } });
}
template <class... Ts> @add_first struct G { using value_type = long; };
static_assert(G<int, int>{}.first() == 2);

// The access in effect: a class's members are private by default.
consteval decorator_result add_hidden(info) {
  return add_members(^^{ static constexpr int hidden = sizeof...(Ts); });
}
template <class... Ts> @add_hidden class H {};
int h = H<int>::hidden; // expected-error {{'hidden' is a private member of 'H<int>'}}

// A member an earlier decorator added, initialized by a constructor.
consteval decorator_result add_extra(info) { return add_members(^^{ int extra = 5; }); }
consteval decorator_result add_ctor(info spec) {
  return add_members(^^{
    constexpr \(id(identifier_of(template_of(spec))))(Ts... ts) : extra((int(ts) + ... + 0)) { }
    constexpr int get() const { return extra + int(sizeof...(Ts)); }
  });
}
template <class... Ts> @add_extra @add_ctor struct K { };
static_assert(K<int, int>(3, 4).get() == 9);

// A member that is not named like the pack.
consteval decorator_result add_count(info) {
  return add_members(^^{ static constexpr int count = 2; });
}
template <class... Ts> @add_count struct L {};
static_assert(L<int>::count == 2);

// Members that queue_meta_function adds to the template reach each of its
// specializations as members added to a complete class.
consteval decorator_result late(info) {
  return add_members(^^{ static constexpr int k = sizeof...(Ts); }); // expected-error {{naming the template parameter pack 'Ts' in members added to a specialization is not implemented yet}}
}
template <class... Ts> struct M {};
M<int> m;
consteval { queue_meta_function(^^M, ^^late); }
