// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec 3.7: macros in templates.
#include <meta>
using seq = std::meta::token_sequence;

struct Pt { int v; };
consteval seq decl_from(seq r, seq name) { return ^^{ int \(name) = (\(r)).v; }; }
consteval decl_from!(this auto&&, ...) = decl_from;

template <class T>
constexpr int g(T t) {
  int before = 1;
  t.decl_from!(k);
  return k + before;
}
static_assert(g(Pt{4}) == 5);

// Step 1, then step 2.
consteval seq show_int(seq, seq) { return ^^{ 1 }; }
consteval show!(int) = show_int;
template <class T>
constexpr int dump(T t) { return show!(t); }
struct Pt2 { int x; };
consteval seq show_pt2(seq, seq) { return ^^{ 2 }; }
consteval show!(Pt2) = show_pt2;
static_assert(dump(1) == 1);
static_assert(dump(Pt2{2}) == 2);

// Step 1 wins even when step 2 would find something more exact.
consteval seq note(seq, seq) { return ^^{ 10 }; }
consteval note!(...) = note;
template <class T>
constexpr int k(T t) { return note!(t); }
consteval seq note_int(seq, seq) { return ^^{ 20 }; }
consteval note!(int) = note_int;
static_assert(k(1) == 10);

// A necessarily dependent call: only step 2.
consteval seq name_impl(seq, seq a) { return ^^{ (\(a)) + 100 }; }
struct HasName {
  consteval name!(int) = name_impl;
};
template <class T>
constexpr int nd(int i) { return T::name!(i); }
static_assert(nd<HasName>(1) == 101);

// Names in the inserted tokens: what was visible at the definition.
constexpr int pick_fn(long) { return 1; }
consteval seq call_pick(seq, seq a) { return ^^{ pick_fn(\(a)) }; }
consteval call_pick!(...) = call_pick;
template <class T>
constexpr int u(T) { return call_pick!(1); }
constexpr int pick_fn(int) { return 2; }
static_assert(u(0) == 1);

// Declaration positions in templates (3.7, 2.6).
namespace declpos {
using namespace std::meta;
// A macro call that depends on a template parameter, where a member
// declaration stands: expanded at each instantiation.
consteval seq field_of(seq, seq args) { return ^^{ \(args) field = 7; }; }
consteval field!(...) = field_of;
template <class T> struct Holder {
  field!(T);
};
static_assert(Holder<long>{}.field == 7);
static_assert(__is_same(decltype(Holder<char>{}.field), char));

// (consteval { }) where a member declaration stands in a template.
template <class T> struct Sized {
  (consteval { queue_injection(^^{ static constexpr int size = \(reflect_constant((int)sizeof(T))); }); })
};
static_assert(Sized<double>::size == sizeof(double));
}

// Neither in a function body nor in a class body: expanded at the definition,
// the result is ordinary template code.
consteval seq typ_of(seq, seq args) { return args; }
consteval typ!(...) = typ_of;
template <class T> constexpr typ!(T) ft(T t) { return t; }
template <class T> using TA = typ!(T*);
template <class T> constexpr (consteval { std::meta::queue_injection(^^{ T }); }) tv = T(3);
static_assert(ft(2) == 2 && __is_same(TA<int>, int *) && tv<long> == 3);

// A call that cannot be expanded at the definition: at an expression position
// it waits, elsewhere in the declaration it is an error.
consteval seq pick_int(seq, seq) { return ^^{ int }; }
consteval seq pick_long(seq, seq) { return ^^{ long }; }
consteval pick!(int) = pick_int;
consteval pick!(long) = pick_long;
template <class T> decltype(pick!(T{})) gpick(T);
template <class T> pick!(T{}) hpick(T);    // expected-error {{no macro 'pick!' accepts the arguments}} expected-error {{expected unqualified-id}}
// There the macro is chosen at the definition: a dependent argument is plain
// tokens, which only '...' accepts.
consteval seq pick_any(seq, seq) { return ^^{ char }; }
consteval pick!(...) = pick_any;
template <class T> pick!(T{}) kpick(T);
static_assert(__is_same(decltype(kpick(1)), char));
template <class T> pick!(1L) kpick2(T);
static_assert(__is_same(decltype(kpick2(1)), long));
template <class T> T::make!() kmake(T);   // expected-error {{cannot be expanded here}} expected-error {{expected unqualified-id}}

// A necessarily dependent call in a variable template's initializer.
consteval seq twice_of(seq, seq a) { return ^^{ (\(a)) * 2 }; }
struct HasTwice { consteval twice!(...) = twice_of; };
template <class T> constexpr int vt = T::twice!(5);
static_assert(vt<HasTwice> == 10);

// The other necessarily dependent forms, and a member macro of the current
// instantiation.
template <class T> struct NDBase { consteval name!(int) = name_impl; };
consteval seq m_impl(seq, seq a) { return ^^{ (\(a)) + 1 }; }
template <class T>
struct NDBox : NDBase<T> {
  consteval m!(...) = m_impl;
  static constexpr int f(T t) {
    return decltype(t)::name!(1) + NDBase<T>::name!(2) + NDBox::m!(3);
  }
};
static_assert(NDBox<HasName>::f(HasName{}) == 101 + 102 + 4);

// Operators in a template: the macro visible at the definition, else the
// built-in meaning.
struct OpW { int v; };
consteval seq add_opw(seq l, seq r) { return ^^{ OpW{ (\(l)).v + (\(r)).v + 1000 } }; }
consteval operator+(OpW, OpW) = add_opw;
template <class T> constexpr T sum(T a, T b) { return a + b; }
static_assert(sum(OpW{1}, OpW{2}).v == 1003);
static_assert(sum(1, 2) == 3);

// Spec 2.5 in a template: braces introduced by macros pair with each other,
// also in the part that waits; never with a brace written in the source.
consteval seq open_impl(seq, seq) { return std::meta::tokenize("{"); }
consteval seq close_impl(seq, seq) { return std::meta::tokenize("}"); }
consteval open!(...) = open_impl;
consteval close!(...) = close_impl;
int braces_nt() { open!() int a = 1; close!() return 0; }
template <class T> int braces(T t) {
  t.decl_from!(k);
  open!() int a = k; close!()
  if (k) open!() return k; close!()
  return 0;
}
int braces_use = braces(Pt{4});
template <class T> int braces_bad(T t) {
  t.decl_from!(k);                     // expected-error {{injected tokens close}}
  { int a = k; close!() }
  return k;
}
int braces_bad_use = braces_bad(Pt{4}); // expected-note {{in instantiation}}


// Spec 3.7 step 1 and 3.5: a member macro of a base that depends on a
// template parameter is not visible at the definition (the namespace-scope
// macro is chosen); a member macro found by ordinary lookup turns off
// argument-dependent lookup, as for a function.
namespace dep_base_macro {
consteval seq at_ns(seq, seq) { return ^^{ 100 }; }
consteval seq at_base(seq, seq) { return ^^{ 10 }; }
consteval which!(...) = at_ns;
template <class T> struct B { consteval which!(...) = at_base; };
struct NB { consteval which!(...) = at_base; };
template <class T> struct D : B<T> {
  constexpr int f(T t) { return which!(t); }
  constexpr int g(T t) { return D::which!(t); }   // named through the class
};
struct U { };
template <class T> struct E : NB {
  constexpr int f(T t) { return which!(t); }      // NB is not dependent
};
struct F : NB {
  constexpr int f(U u) { return which!(u); }      // member found: no ADL
};
static_assert(D<int>().f(1) == 100);
static_assert(D<U>().f(U{}) == 100);
static_assert(D<int>().g(1) == 10);
static_assert(E<U>().f(U{}) == 10);
static_assert(F().f(U{}) == 10);
}
