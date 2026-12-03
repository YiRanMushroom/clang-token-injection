// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s \
// RUN:   -fexperimental-new-constant-interpreter -Wno-unused-value \
// RUN:   -Wno-tautological-compare

// P4101R1 consteval-only values (C++26): a consteval-only value (a non-null
// reflection, a pointer to an immediate function or into an immediate object)
// outside an immediate function context makes the enclosing
// immediate-escalating function immediate, and is ill-formed otherwise. A
// variable that is not constexpr is never initialized with one. Behaviour as
// the GCC fork (diagnostic wording differs).

using info = decltype(^^int);

consteval int plus1(int x) { return x + 1; }
consteval info refl() { return ^^int; }
void f(info) {}
info g(info x) { return x; } // a run-time info: fine
struct S { info m; int i; };

//===-- Valid: immediate variables, template parameter objects, null values.
template <auto V> struct C {};
auto c1 = C<plus1>();               // a template parameter object may be an
auto c2 = C<^^char>();              // immediate object
template <S> struct TS {};
TS<S{^^int, 1}> ts;
info n;                             // the null reflection
info n2 = info();
S s0{};
constexpr info r = ^^int; // #r
constexpr const info *q = &r;
constexpr info arr[] = {^^int, ^^char};
constexpr const info *pa = arr;
constexpr const info &cr = ^^int;
int i0 = (^^int, 42);               // constant initialization: its value counts

//===-- A variable that is not constexpr, with constant initialization.
auto d1 = ^^int;            // expected-error {{'d1' is initialized with a consteval-only value but is not declared constexpr}} expected-note {{a reflection is a consteval-only value}}
const info d2 = ^^int;      // expected-error {{'d2' is initialized with a consteval-only value}} expected-note {{a reflection is a consteval-only value}}
constinit info d3 = ^^int;  // expected-error {{'d3' is initialized with a consteval-only value}} expected-note {{a reflection is a consteval-only value}}
static info d4 = refl();    // expected-error {{'d4' is initialized with a consteval-only value}} expected-note {{a reflection is a consteval-only value}}
S d5{^^int, 1};             // expected-error {{'d5' is initialized with a consteval-only value}} expected-note {{a reflection is a consteval-only value (subobject m)}}
const info *d6 = &r;        // expected-error {{'d6' is initialized with a consteval-only value}} expected-note {{a pointer into the immediate object 'r' is a consteval-only value}}
const void *d7 = (const void *)&r; // expected-error {{'d7' is initialized with a consteval-only value}} expected-note {{a pointer into the immediate object 'r' is a consteval-only value}}

//===-- Function scope.
void locals() {
  constexpr auto r2 = ^^int; // #r2
  auto z = r2;               // expected-error {{'z' is initialized with a consteval-only value but is not declared constexpr}}
                             // expected-note@#r2 {{'r2' is an immediate variable: its value has a consteval-only constituent}}
  info z2 = r;               // expected-error {{'z2' is initialized with a consteval-only value}}
                             // expected-note@#r {{'r' is an immediate variable}}
  S s{.m = ^^int};           // expected-error {{'s' is initialized with a consteval-only value}}
  bool b1 = (r == r);        // expected-error {{'b1' is initialized with a consteval-only value}}
                             // expected-note@#r {{'r' is an immediate variable}}
  int i1 = (^^int, 42);      // expected-error {{'i1' is initialized with a consteval-only value}}
  auto x = refl();           // expected-error {{'x' is initialized with a consteval-only value}} expected-note {{a reflection is a consteval-only value}}
  ^^int;                     // expected-error {{consteval-only value outside an immediate function context}}
  f(^^int);                  // expected-error {{consteval-only value outside an immediate function context}}
  f(refl());                 // expected-error {{consteval-only value outside an immediate function context}} expected-note {{a reflection is a consteval-only value}}
  f(r);                      // expected-error {{consteval-only value outside an immediate function context}}
                             // expected-note@#r {{'r' is an immediate variable}}
  if (r == ^^int) {}         // expected-error 2{{consteval-only value outside an immediate function context}}
                             // expected-note@#r {{'r' is an immediate variable}}

  // Valid: manifestly constant-evaluated, unevaluated, within an immediate
  // invocation, or a null reflection.
  constexpr info r3 = r2;
  const bool b2 = (r == r);  // usable in constant expressions
  bool b3 = (n == n);
  int sz = sizeof(^^int);
  decltype(^^int) dz;
  if consteval { f(^^int); }
  if constexpr (^^int == ^^int) {}
  static_assert(^^int == ^^int);
  constexpr int p = plus1(1);
  (void)b2; (void)b3; (void)sz; (void)dz; (void)p;
}

consteval void in_immediate() {
  constexpr auto r4 = ^^int;
  auto z = r4;
  f(^^int);
  (void)z;
}

//===-- Escalation.
template <class T> constexpr info t1() { return ^^T; }
consteval void calls_t1() { auto x = t1<int>(); (void)x; }
void discards_t1() {
  (void)t1<int>(); // expected-error {{consteval-only value outside an immediate function context}} expected-note {{a reflection is a consteval-only value}}
}

template <class T> constexpr int e1() { info x = ^^T; return 0; } // #e1
int e1_value = e1<int>();
void e1_address() {
  int (*p)() = &e1<int>; // expected-error {{cannot take address of immediate function 'e1<int>' outside of an immediate invocation}}
  // expected-note@#e1 {{declared here}}
  // expected-note@#e1 {{'e1<int>' is an immediate function because its body contains an expression with a consteval-only value}}
  (void)p;
}

auto lam = [] { return ^^int; };
void calls_lam() {
  lam(); // expected-error {{consteval-only value outside an immediate function context}} expected-note {{a reflection is a consteval-only value}}
}

// A constexpr function that is not a template specialization does not escalate.
constexpr info h1() { return ^^int; } // expected-error {{consteval-only value outside an immediate function context}}

// A function template specialization that is not constexpr does not escalate.
template <info R> void tp() { f(R); } // expected-error {{consteval-only value outside an immediate function context}} expected-note {{a reflection is a consteval-only value}}
void calls_tp() { tp<^^int>(); }      // expected-note {{in instantiation of function template specialization 'tp<^^int>' requested here}}

// Default member initializers count where they are used.
struct D { info m = ^^int; };
void uses_D() {
  D d;   // expected-error {{consteval-only value}} expected-note {{a reflection is a consteval-only value (subobject m)}}
  D d2{}; // expected-error {{'d2' is initialized with a consteval-only value}}
  (void)d; (void)d2;
}
struct U { info m = ^^int; U() {} }; // expected-error {{consteval-only value outside an immediate function context}}

// A structured binding designates its decomposed variable.
constexpr auto [bx, bi] = S{^^int, 1}; // #sb
void uses_binding() {
  auto y = bx; // expected-error {{'y' is initialized with a consteval-only value}}
               // expected-note@#sb {{is an immediate variable}}
}

// GCC accepts this (it folds the member read away); the temporary of the
// immediate invocation is an immediate object outliving the constant
// evaluation ([expr.const.const]/3).
consteval S mk() { return {^^int, 1}; }
void member_of_result() {
  int k = mk().i; // expected-error {{'k' is initialized with a consteval-only value}} expected-note {{a reflection is a consteval-only value (subobject m)}}
  (void)k;
}
