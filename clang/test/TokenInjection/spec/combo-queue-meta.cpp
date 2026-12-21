// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Combinations, spec 15.3: queue_meta_function on complete classes, other
// entities and templates, with hooks for moments that have passed and
// specializations formed before the call.
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

consteval int count(info e) { return annotations_of(e).size(); }
template <int N> consteval decorator_result nb(info e) {
  annotate(e, reflect_constant(N));
  return keep();
}
template <int N> consteval decorator_result st(info c) {
  return add_members(^^{ static constexpr int \(id("s", N)) = \(reflect_constant(N)); });
}

// (1) A class with its own decorators: queue_meta_function adds to it later.
consteval void fin_ok(info c) { if (!is_complete_type(c)) throw 1; }
consteval decorator_result own(info) { return on_finalize(^^fin_ok).with_next(add_members(^^{ int y; })); }
@own struct C1 { int x; };
consteval { queue_meta_function(^^C1, ^^st<1>); }
static_assert(C1::s1 == 1 && sizeof(C1) == 2 * sizeof(int));

// (2) fn returns hooks whose moments have passed: on_class_completing,
// on_finalize, on_definition; all run at once, each limited to 15.1.
consteval void add2(info c) { queue_injection(c, ^^{ static constexpr int via_cc = 2; }); }
consteval void add3(info c) { queue_injection(c, ^^{ static constexpr int via_fin = 3; }); }
consteval void add4(info c) { queue_injection(c, ^^{ static constexpr int via_def = 4; }); }
consteval decorator_result hooks(info) {
  return on_class_completing(^^add2).with_next(on_finalize(^^add3)).with_next(on_definition(^^add4));
}
struct C2 { };
consteval { queue_meta_function(^^C2, ^^hooks); }
static_assert(C2::via_cc == 2 && C2::via_fin == 3 && C2::via_def == 4);

// (3) A passed hook that adds a non-static data member: an error.
consteval void field(info c) { queue_injection(c, ^^{ int f; }); }
consteval decorator_result cc_field(info) { return on_class_completing(^^field); }
struct C3 { };
consteval { queue_meta_function(^^C3, ^^cc_field); } // expected-error {{non-static data member}}

// (4) fn returns then() of another info metafunction: it runs next, also on
// the complete class.
consteval decorator_result chain(info) { return then(^^st<5>).with_next(add_members(^^{ static constexpr int c5 = 5; })); }
struct C4 { };
consteval { queue_meta_function(^^C4, ^^chain); }
static_assert(C4::s5 == 5 && C4::c5 == 5);

// (5) fn returns define_outside: declared after the class's scope.
namespace n5 { struct C5 { }; }
consteval decorator_result out5(info c) { return define_outside(^^{ constexpr int out5_v = 5; }); }
consteval { queue_meta_function(^^n5::C5, ^^out5); }
static_assert(n5::out5_v == 5);

// (6) A function, not yet defined: on_definition waits for the definition;
// annotate at once.
consteval void def_seen(info f) { annotate(f, reflect_constant(6)); }
consteval decorator_result od(info f) { annotate(f, reflect_constant(60)); return on_definition(^^def_seen); }
int f6();
consteval { queue_meta_function(^^f6, ^^od); }
static_assert(count(^^f6) == 1);
int f6() { return 0; }
static_assert(count(^^f6) == 2);

// (7) A function already defined: on_definition has passed and runs at once.
int f7() { return 0; }
consteval { queue_meta_function(^^f7, ^^od); }
static_assert(count(^^f7) == 2);

// (8) A variable: annotate, on_finalize (passed, at once).
consteval void vfin(info v) { annotate(v, reflect_constant(8)); }
consteval decorator_result vd(info) { return on_finalize(^^vfin); }
int v8 = 1;
consteval { queue_meta_function(^^v8, ^^vd); }
static_assert(count(^^v8) == 1);

// (9) A specialization of a class template, complete: as a complete class.
template <class T> struct B9 { T v; };
B9<int> b9;
consteval { queue_meta_function(^^B9<int>, ^^st<9>); }
static_assert(B9<int>::s9 == 9);

// (10) On a template: on_instantiation runs for each specialization
// instantiated after the call, while it is open; one instantiated before
// does not get it (its instantiation is over).
template <class T> struct B10 { T v; };
B10<int> b10;                        // instantiated before the call
B10<long>* p10;                      // formed, not instantiated
consteval decorator_result inst10(info) { return on_instantiation(^^st<10>); }
consteval { queue_meta_function(^^B10, ^^inst10); }
template <class C> constexpr bool has_s10 = requires { C::s10; };
static_assert(!has_s10<B10<int>>);
static_assert(B10<long>::s10 == 10);
static_assert(B10<char>::s10 == 10);

// (11) on_instantiation may add a non-static data member and a constructor,
// as one the template's own decorator attaches.
consteval decorator_result fld(info spec) {
  return add_members(^^{ int extra = 7; \(id(identifier_of(template_of(spec))))(int, int) { } });
}
consteval decorator_result inst11(info) { return on_instantiation(^^fld); }
template <class T> struct B11 { T v; B11() = default; };
consteval { queue_meta_function(^^B11, ^^inst11); }
B11<int> b11(1, 2);
static_assert(sizeof(B11<int>) == 2 * sizeof(int));

// (12) On a template with its own decorators before and after the head.
template <class T> @nb<1> struct B12 { };
B12<int> b12;
consteval decorator_result inst12(info) { return on_instantiation(^^nb<2>); }
consteval { queue_meta_function(^^B12, ^^inst12); }
static_assert(count(^^B12<int>) == 1);
static_assert(count(^^B12<long>) == 2);

// (13) A function template: on_substitution runs for specializations formed
// before the call and for new ones.
consteval void fsub(info s) { annotate(s, reflect_constant(13)); }
consteval decorator_result fs(info) { return on_substitution(^^fsub); }
template <class T> T f13(T t) { return t; }
int i13 = f13(1);
consteval { queue_meta_function(^^f13, ^^fs); }
static_assert(count(^^f13<int>) == 1);
long l13 = f13(1L);
static_assert(count(^^f13<long>) == 1);

// (14) queue_meta_function from inside a metafunction applied by
// queue_meta_function: takes effect after it.
struct C14a { };
struct C14b { };
consteval decorator_result nest(info) {
  queue_meta_function(^^C14b, ^^st<14>);
  return keep();
}
consteval { queue_meta_function(^^C14a, ^^nest); }
static_assert(C14b::s14 == 14);

// (15) fn on a member function of a class: annotate and define_outside.
struct C15 { int g(); };
consteval decorator_result mem15(info m) {
  annotate(m, reflect_constant(15));
  return define_outside(^^{ constexpr int out15 = 15; });
}
consteval { queue_meta_function(^^C15::g, ^^mem15); }
static_assert(count(^^C15::g) == 1 && out15 == 15);

// (16) add_members on something that is not a class: an error as for a
// decorator (9.1).
int v16;
consteval { queue_meta_function(^^v16, ^^st<16>); } // expected-error {{}}

// (17) discard: an error.
consteval decorator_result dis(info) { return discard(); }
int v17;
consteval { queue_meta_function(^^v17, ^^dis); } // expected-error {{}}

// (18) Applied twice with different functions in one block: in order.
struct C18 { };
consteval decorator_result cnt(info c) {
  return add_members(^^{ static constexpr int seen = \(reflect_constant((int)static_data_members_of(c, access_context::unchecked()).size())); });
}
consteval {
  queue_meta_function(^^C18, ^^st<18>);
  queue_meta_function(^^C18, ^^cnt);
}
static_assert(C18::seen == 1);

// (19) on_derived attached later: classes derived before have passed that
// moment and get it at once (8.1), under 15.1; later ones as usual.
consteval decorator_result reg(info) { return add_members(^^{ static constexpr bool registered = true; }); }
consteval decorator_result root(info) { return on_derived(^^reg); }
struct B19 { };
struct D19a : B19 { };
struct D19i : D19a { };
consteval { queue_meta_function(^^B19, ^^root); }
struct D19b : B19 { };
static_assert(D19a::registered && D19b::registered && D19i::registered);

// (20) On a class that is still open (spec fc6ab33): applied to it, under the
// limits of 15.1.
struct O20 {
  int a;
  consteval { queue_meta_function(^^O20, ^^st<20>); }
  int b = s20;
};
static_assert(O20::s20 == 20 && sizeof(O20) == 2 * sizeof(int));
consteval decorator_result field20(info) { return add_members(^^{ int f; }); }
struct O21 { consteval { queue_meta_function(^^O21, ^^field20); } }; // expected-error {{cannot add a non-static data member to 'O21' from a metafunction applied with 'queue_meta_function'}}
static_assert(sizeof(O21) == 1);

// (21) add_members on a class template: template code within the "Allowed"
// column, also for the specializations instantiated before.
template <class T> struct T21 { T v; };
T21<int> t21;
consteval decorator_result tt21(info) {
  return add_members(^^{ static constexpr int sz = sizeof(T); using ptr = T*; });
}
consteval { queue_meta_function(^^T21, ^^tt21); }
static_assert(T21<int>::sz == sizeof(int) && __is_same(T21<int>::ptr, int*));
static_assert(T21<char>::sz == 1 && __is_same(T21<char>::ptr, char*));
static_assert(sizeof(T21<char>) == 1);

// (22) spec b195062 (15.3): then() of a token decorator from a metafunction
// applied with queue_meta_function, on a class declared without decorators:
// the tokens of the declaration as written.
consteval decorator_result t22(seq d) {
  if (d != ^^{ struct C22 { int x; /* comment */ }; }) throw 1;
  return keep();
}
consteval decorator_result th22(info) { return then(^^t22); }
struct C22 { int x; /* comment */ };
consteval { queue_meta_function(^^C22, ^^th22); }
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
