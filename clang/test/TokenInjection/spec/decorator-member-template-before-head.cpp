// Spec 12.1, 12.4 (FIX-DECORATOR-MEMBER-TEMPLATE-BEFORE-HEAD): a decorator
// written before the template-head of a function template runs once, on the
// template. For a member function template of a class template that is the
// member template of each specialization, E<X>::h, decorated with its
// declaration when E<X> is instantiated; not again for a specialization of h.
// Spec 12.5 (5226b77): the same for member class and variable templates; a
// decorator after the head runs on each specialization of the member template.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;

// Records the decorated entity on its parent (or on itself at namespace scope).
struct rec { info entity; };
struct mark {
  consteval decorator_result operator()(info m) const {
    annotate(is_namespace(parent_of(m)) ? m : parent_of(m), reflect_constant(rec{m}));
    return keep();
  }
};
consteval int recs(info c) {
  int n = 0;
  for (info a : annotations_of(c))
    if (remove_const(type_of(a)) == ^^rec) ++n;
  return n;
}
consteval info recorded(info c) {
  for (info a : annotations_of(c))
    if (remove_const(type_of(a)) == ^^rec) return extract<rec>(a).entity;
  return {};
}
consteval info member_template(info c) {
  for (info m : members_of(c, access_context::unchecked()))
    if (is_function_template(m)) return m;
  return {};
}

// Namespace scope: once, on the template.
inline constexpr struct {
  consteval decorator_result operator()(info m) const {
    return define_outside(^^{ constexpr ::std::meta::info ns_decorated = \(reflect_constant(m)); });
  }
} ns_mark;
@ns_mark template <class U> void nh(U) {}
static_assert(is_function_template(ns_decorated) && ns_decorated == ^^nh);

// A member of a class template: with the class instantiation, on the member
// template of that specialization.
template <class T> struct C {
  @mark{} template <info X> void h() const {}
};
static_assert(recs(^^C<int>) == 1);
static_assert(is_function_template(recorded(^^C<int>)));
static_assert(recorded(^^C<int>) == member_template(^^C<int>));
static_assert(recs(^^C<long>) == 1 && recorded(^^C<long>) != recorded(^^C<int>));
constexpr void use() { C<int>{}.h<^^int>(); C<int>{}.h<^^long>(); }   // no further run
static_assert(recs(^^C<int>) == 1);

// When the class is instantiated, not later.
consteval decorator_result boom(info) { throw 1; }
template <class T> struct E {
  @boom template <class U> void f() {}   // expected-error {{the call of the decorator is not a constant expression}}
};
E<char> e;                               // the decorator runs here

// A member class template: the same, before the head; after it, on each of
// its specializations.
template <class T> struct F { @boom template <class U> struct MT { }; };   // expected-error {{the call of the decorator is not a constant expression}}
F<char> f;                                // the decorator runs here
template <class T> struct F2 { template <class U> @boom struct MT { }; };
F2<char> f2;                              // OK: no specialization of MT formed yet

// A member variable template: once, with the class instantiation, also when a
// specialization is used later.
template <class T> struct VT { @mark{} template <class U> static constexpr int v = 1; };
static_assert(recs(^^VT<int>) == 1);
constexpr int vu = VT<int>::v<long>;
static_assert(vu == 1 && recs(^^VT<int>) == 1);

// A member class template: the same; its specializations do not run it again.
template <class T> struct CT { @mark{} template <class U> struct MT { }; };
static_assert(recs(^^CT<int>) == 1);
CT<int>::MT<long> ctm;
static_assert(recs(^^CT<int>) == 1);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
