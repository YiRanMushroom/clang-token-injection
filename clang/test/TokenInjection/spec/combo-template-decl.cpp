// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Combinations, spec 3.7: macro calls in template declarations (outside
// function and class bodies) mixed with ordinary template code.
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

consteval seq typ_of(seq, seq args) { return args; }
consteval typ!(...) = typ_of;
consteval seq pick_int(seq, seq) { return ^^{ (char)0 }; }
consteval seq pick_long(seq, seq) { return ^^{ 0L }; }
consteval pick!(int) = pick_int;
consteval pick!(long) = pick_long;
consteval seq val_int(seq, seq) { return ^^{ 1 }; }
consteval seq val_long(seq, seq) { return ^^{ 2 }; }
consteval val!(int) = val_int;
consteval val!(long) = val_long;

// (1) A member template of an ordinary class: the declaration rule.
struct S1 {
  template <class T> typ!(T) f(T t) { return t; }
  template <class T> decltype(pick!(T{})) g(T); // expected-error {{call to macro 'pick!' cannot be expanded where the choice of the macro depends on a template parameter}}
};
static_assert(__is_same(decltype(S1{}.f(1L)), long));

// (2) A member template of a class template, defined outside: the macro in
// the out-of-line declaration.
template <class T> struct S2 {
  template <class U> U f(U);
};
template <class T> template <class U> typ!(U) S2<T>::f(U u) { return u; }
static_assert(__is_same(decltype(S2<int>{}.f(1L)), long));

// (3) A default template argument and a default function argument.
template <class T, class U = typ!(T*)> constexpr int dflt(T, U = nullptr) { return 3; }
static_assert(dflt(1) == 3);
template <class T> constexpr int darg(T t, int k = val!(T{})) { return k; } // expected-error {{call to macro 'val!' cannot be expanded where the choice of the macro depends on a template parameter}}

// (4) requires-clause and noexcept: a typed call with a dependent argument
// does not wait there either (restrictive 3a.5, P3294 bb3efe0).
template <class T> void ne(T) noexcept(val!(T{}) == 1); // expected-error {{call to macro 'val!' cannot be expanded where the choice of the macro depends on a template parameter}}
template <class T> requires (val!(T{}) == 1) int rq(T); // expected-error {{call to macro 'val!' cannot be expanded where the choice of the macro depends on a template parameter}}

// (5) A variable template with a waiting initializer, and an explicit
// specialization of it.
template <class T> constexpr int vt = val!(T(1)); // expected-error {{call to macro 'val!' cannot be expanded where the choice of the macro depends on a template parameter}}
template <> constexpr int vt<char> = 9;
static_assert(vt<char> == 9);

// (6) A function template with decltype(macro) return type, explicitly
// instantiated and explicitly specialized.
template <class T> decltype(pick!(T{})) h6(T) { return 0; } // expected-error {{call to macro 'pick!' cannot be expanded where the choice of the macro depends on a template parameter}}

// (7) An alias template used inside a class template and a function body.
template <class T> using A7 = typ!(T const);
template <class T> struct S7 { A7<T> v; };
static_assert(__is_same(decltype(S7<int>::v), const int));
template <class T> constexpr bool f7() { A7<T> x{}; return __is_same(decltype(x), const T); }
static_assert(f7<long>());

// (8) Overloads whose return types come from macros: partial ordering sees
// the expanded declarations.
template <class T> typ!(int) ov(T) { return 1; }
template <class T> typ!(long) ov(T*) { return 2; }
static_assert(__is_same(decltype(ov((int*)nullptr)), long));

// (9) A friend function template in a class, the macro in its return type.
struct S9 {
  template <class T> friend typ!(T) fr(S9, T t) { return t; }
};
static_assert(__is_same(decltype(fr(S9{}, 1L)), long));

// (10) A dependent macro call in a parameter type: not an expression, so
// the macro is chosen at the definition; only '...' takes the plain tokens,
// a typed macro whose choice needs T is ill-formed (3a.5).
template <class T> void p10(typ!(T) x);
template <class T> void p11(pick!(T{}) x);   // expected-error {{call to macro 'pick!' cannot be expanded where the choice of the macro depends on a template parameter}}

// (11) A dependent call in a class template's base-specifier list: the
// class body is not entered yet; the declaration rule applies.
template <class T> struct B11 { int b = 11; };
template <class T> struct S11 : typ!(B11<T>) { };
static_assert(S11<int>{}.b == 11);

// (12) A (consteval { }) block in a template declaration, beside ordinary
// template code in the body.
template <class T> (consteval { queue_injection(^^{ long }); }) f12(T t) { T u = t; return u; }
static_assert(__is_same(decltype(f12(1)), long));

// (13) A concept with a macro in its constraint expression.
template <class T> concept C13 = val!(T{}) == 2; // expected-error {{call to macro 'val!' cannot be expanded where the choice of the macro depends on a template parameter}}

// (14) A macro call or a (consteval { }) block in a base-specifier (a call
// may stand anywhere), outside and inside templates.
struct B14 { int b = 14; };
struct X14 : typ!(B14) { };
struct Y14 : public virtual typ!(B14) { };
struct Z14 : (consteval { queue_injection(^^{ B14 }); }) { };
static_assert(X14{}.b + Z14{}.b == 28);
template <class T> struct W14 : (consteval { queue_injection(^^{ B11<T> }); }) { };
static_assert(W14<int>{}.b == 11);
