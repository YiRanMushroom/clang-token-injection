// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec 3.7: macros in templates. A call is expanded where the template is
// defined; nothing waits. (The examples of 3.7 themselves are
// clang/test/Spec/3-7-*.cpp.)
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

// A typed macro with an argument that depends on a template parameter: a
// dependent expression, chosen at the instantiation among the macros found
// where the template is defined (no argument-dependent lookup for
// name!(...), P3294 89891be; the receiver form has it: Spec/3-7-2.cpp).
consteval seq show_int(seq, seq) { return ^^{ 1 }; }
consteval seq show_long(seq, seq) { return ^^{ 3 }; }
consteval show!(int) = show_int;
consteval show!(long) = show_long;
template <class T>
constexpr int dump(T t) { return show!(t); }    // expected-error {{no macro 'show!' accepts the arguments}}
struct Pt2 { int x; };
consteval seq show_pt2(seq, seq) { return ^^{ 2 }; }
consteval show!(Pt2) = show_pt2;
static_assert(dump(1) == 1 && dump(1L) == 3);
int dump_pt2 = dump(Pt2{2});                    // show!(Pt2) is declared after the template
static_assert(show!(Pt2{2}) == 2);

// Only macros that take raw tokens are found: expanded where the template is
// defined. One declared later is no candidate, also when it is more exact.
consteval seq note(seq, seq) { return ^^{ 10 }; }
consteval note!(...) = note;
template <class T>
constexpr int k(T t) { return note!(t); }
consteval seq note_int(seq, seq) { return ^^{ 20 }; }
consteval note!(int) = note_int;
static_assert(k(1) == 10);

// No macro of that name where the template is defined: an error there, also
// with a dependent argument (nothing can find one later: no
// argument-dependent lookup for name!(...)).
template <class T> void none(T t) { no_such!(1); }   // expected-error {{there is no macro 'no_such!'}}
template <class T> void later_only(T t) { no_such!(t); } // expected-error {{there is no macro 'no_such!'}}

// A macro name that depends on a template parameter: an error where the
// template is defined, in every position.
consteval seq name_impl(seq, seq a) { return ^^{ (\(a)) + 100 }; }
struct HasName {
  consteval name!(int) = name_impl;
};
template <class T>
constexpr int nd(int i) { return T::name!(i); }      // expected-error {{the name of macro 'name!' depends on a template parameter}}
template <class T> constexpr int vt = T::twice!(5);  // expected-error {{the name of macro 'twice!' depends on a template parameter}}
template <class T> T::make!() kmake(T);              // expected-error {{the name of macro 'make!' depends on a template parameter}} expected-error {{expected unqualified-id}}
template <class T> struct NDBase { consteval name!(int) = name_impl; };
consteval seq m_impl(seq, seq a) { return ^^{ (\(a)) + 1 }; }
template <class T>
struct NDBox : NDBase<T> {
  consteval m!(...) = m_impl;
  static constexpr int f(T t) {
    return decltype(t)::name!(1) +       // expected-error {{the name of macro 'name!' depends on a template parameter}}
           NDBase<T>::name!(2);          // expected-error {{the name of macro 'name!' depends on a template parameter}}
  }
  static constexpr int ok(T t) { return NDBox::m!(3); }
};
static_assert(NDBox<HasName>::ok(HasName{}) == 4);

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
// A macro call where a member declaration stands: expanded where the class
// template is defined; what it declares is an ordinary member, and a member
// declared after it can be defined outside the class.
consteval seq field_of(seq, seq args) { return ^^{ \(args) field = 7; }; }
consteval field!(...) = field_of;
template <class T> struct Holder {
  field!(T);
  int after() const;
};
template <class T> int Holder<T>::after() const { return field; }
static_assert(Holder<long>{}.field == 7);
static_assert(__is_same(decltype(Holder<char>{}.field), char));

// (consteval { }) where a member declaration stands in a template (2.6): it
// runs once, where the template is defined; a template parameter in its
// tokens is only a token, in its own code it is not known.
template <class T> struct Sized {
  (consteval { queue_injection(^^{ static constexpr int size = sizeof(T); }); })
};
static_assert(Sized<double>::size == sizeof(double));
template <class T> struct SizedNow {
  (consteval { queue_injection(^^{ static constexpr int size = \(reflect_constant((int)sizeof(T))); }); }) // expected-error {{'sizeof(T)' is not a constant expression: 'T' is a template parameter}}
};
}

// Neither in a function body nor in a class body: the same.
consteval seq typ_of(seq, seq args) { return args; }
consteval typ!(...) = typ_of;
template <class T> constexpr typ!(T) ft(T t) { return t; }
template <class T> using TA = typ!(T*);
template <class T> constexpr (consteval { std::meta::queue_injection(^^{ T }); }) tv = T(3);
static_assert(ft(2) == 2 && __is_same(TA<int>, int *) && tv<long> == 3);

// A typed macro with a dependent argument: where an expression can stand it
// is a dependent expression; elsewhere the argument is plain tokens, which
// only '...' accepts.
consteval seq pick_int(seq, seq) { return ^^{ int }; }
consteval seq pick_long(seq, seq) { return ^^{ long }; }
consteval pick!(int) = pick_int;
consteval pick!(long) = pick_long;
template <class T> decltype(pick!(T{})) gpick(T);
template <class T> pick!(T{}) hpick(T);    // expected-error {{no macro 'pick!' accepts the arguments}} expected-error {{expected unqualified-id}}
consteval seq pick_any(seq, seq) { return ^^{ char }; }
consteval raw!(...) = pick_any;
template <class T> raw!(T{}) kpick(T);
static_assert(__is_same(decltype(kpick(1)), char));
template <class T> pick!(1L) kpick2(T);
static_assert(__is_same(decltype(kpick2(1)), long));

// Operators in a template: the macro visible at the definition, else the
// built-in meaning.
struct OpW { int v; };
consteval seq add_opw(seq l, seq r) { return ^^{ OpW{ (\(l)).v + (\(r)).v + 1000 } }; }
consteval operator+(OpW, OpW) = add_opw;
template <class T> constexpr T sum(T a, T b) { return a + b; }
static_assert(sum(OpW{1}, OpW{2}).v == 1003);
static_assert(sum(1, 2) == 3);

// Spec 2.5 in a template: braces introduced by macros pair with each other;
// never with a brace written in the source.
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

// Spec 2.4, 3.5 and 3.7: a macro call written in a class template is read
// where the template is defined, so a member macro of a base that depends on
// a template parameter is not found there (the namespace-scope macro is, if
// there is one). Tokens that a plain block injects are read when the class is
// instantiated, and are looked up as if written in the template (archive
// behavior-restrictive.md 3a.1 by default): there it is not found either,
// and the namespace-scope macro is. A member macro
// found by ordinary lookup turns off argument-dependent lookup, as for a
// function.
namespace dep_base_macro {
consteval seq at_ns(seq, seq) { return ^^{ 100 }; }
consteval seq at_base(seq, seq) { return ^^{ 10 }; }
consteval which!(...) = at_ns;
template <class T> struct B { consteval which!(...) = at_base; consteval only_base!(...) = at_base; };
struct NB { consteval which!(...) = at_base; };
template <class T> struct D : B<T> {
  constexpr int out(T t) const;
  constexpr int f(T t) { return which!(t); }
  constexpr int g(T t) { return D::only_base!(t); }   // expected-error {{there is no macro 'only_base!'}}
  template <class V> constexpr int h(V v) { return which!(v); }
  consteval { queue_injection(^^{ constexpr int inj() const { return which!(1); } }); }
};
template <class T> constexpr int D<T>::out(T t) const { return which!(t); }
struct U { };
template <class T> struct E : NB {
  constexpr int f(T t) { return which!(t); }      // NB is not dependent
};
struct F : NB {
  constexpr int f(U u) { return which!(u); }      // member found: no ADL
};
static_assert(D<int>().f(1) == 100);
static_assert(D<U>().f(U{}) == 100);
static_assert(D<int>().h('a') == 100);
static_assert(D<int>().inj() == 100);
static_assert(D<int>().out(1) == 100);
static_assert(D<U>().out(U{}) == 100);
static_assert(E<U>().f(U{}) == 10);
static_assert(F().f(U{}) == 10);
}

// Spec 3.7 (f53c243), operators in a template: at the instantiation the choice
// of 3.6: operator macros visible at the definition or found through the
// operand types, together; else operator functions and built-ins by standard
// lookup.
namespace op_steps {
struct W { int v; };
constexpr W operator+(W a, W b) { return W{a.v + b.v}; }
struct X { int v; };
struct Y { int v; };
struct Z { int v; };
consteval seq add_z(seq l, seq r) { return ^^{ Z{ (\(l)).v + (\(r)).v + 1000 } }; }
consteval operator+(Z, Z) = add_z;                         // a macro at the definition
template <class T> constexpr T sum(T a, T b) { return a + b; }
template <class T> constexpr T sum2(T a, T b) { T r = a + b; return r; }
template <class T> struct S {
  constexpr T m(T a, T b) const { return a + b; }
  T d = T{1} + T{2};
};
template <class T> constexpr T sum_x(T a, T b) { return a + b; }
consteval seq add_w(seq l, seq) { return ^^{ (\(l)) }; }
consteval operator+(W, W) = add_w;                         // after, found through W: chosen before the function
consteval seq add_x(seq l, seq) { return ^^{ decltype(\(l)){ 7 } }; }
consteval operator+(X, X) = add_x;                         // after, no function
constexpr Y operator+(Y a, Y b) { return Y{a.v + b.v}; }   // after, no macro
constexpr Z operator+(Z, Z) { return Z{-1}; }              // after: the macro is chosen
static_assert(sum(W{1}, W{2}).v == 1 && sum2(W{1}, W{2}).v == 1);
static_assert(S<W>{}.m(W{1}, W{2}).v == 1 && S<W>{}.d.v == 1);
static_assert(sum_x(X{1}, X{2}).v == 7);
static_assert(sum(Y{1}, Y{2}).v == 3 && sum2(Y{1}, Y{2}).v == 3);
static_assert(sum(Z{1}, Z{2}).v == 1003 && sum2(Z{1}, Z{2}).v == 1003);
static_assert(S<Z>{}.m(Z{1}, Z{2}).v == 1003 && S<Z>{}.d.v == 1003);
static_assert((W{1} + W{2}).v == 1 && (X{1} + X{2}).v == 7);   // not in a template: the macro
}

// Spec 3.7: name<args>!(...) whose written template arguments depend on a
// template parameter is a dependent expression where an expression can
// stand, also in a member template of a class template.
namespace tmpl_args_wait {
template <class U> consteval seq size_impl(seq, seq) { return ^^{ sizeof(\(^^U)) }; }
template <class U> consteval size_of!(...) = size_impl<U>;
template <class T> constexpr auto f(T) -> decltype(size_of<T>!()) { return sizeof(T); }
template <class T> constexpr decltype(size_of<T>!()) f2(T) { return sizeof(T); }
template <class T> constexpr int vt = size_of<T>!();
template <class U> struct S {
  template <class T>
  static constexpr auto g(T) -> decltype(size_of<T>!() + size_of<U>!()) {
    return sizeof(T) + sizeof(U);
  }
  static constexpr decltype(size_of<U>!()) h() { return 0; }
};
static_assert(f(1) == sizeof(int) && f2('a') == 1 && vt<short> == sizeof(short));
static_assert(S<char>::g(1) == sizeof(int) + 1 && S<char>::h() == 0);
template <class T> size_of<T>!() bad(T);   // expected-error {{cannot be expanded here}} expected-error {{expected unqualified-id}}
}
