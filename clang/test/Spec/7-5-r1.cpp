// recon/spec/behavior.md 7.5 (GAP-7-5-DECL-IN-STATEMENT): a variable declared in a for-init, in the
// init-statement of an if or switch, in a condition or in a range-for may be decorated. A token
// decorator receives the declaration up to the ';', ')' or ':' that ends it there, without it;
// replace tokens are parsed as a declaration of that place, with no terminating ';'.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval decorator_result rl(info v) { return replace(^^{ long \(id(identifier_of(v))) = 7 }); }
consteval decorator_result rr(info v) { return replace(^^{ long \(id(identifier_of(v))) }); }
consteval decorator_result si(info v) { set_initializer(v, ^^{ = 42 }); return keep(); }
consteval decorator_result tg(info v) { annotate(v, reflect_constant(5)); return keep(); }

// Each place, outside a template: replace and set_initializer.
constexpr int for_init() { for (@rl int i = 1; i < 0;) {} for (@si int i = 1; ;) return i; }
constexpr int if_init() { if (@rl int e = 1; true) return sizeof(e) + e; return 0; }
constexpr int if_cond() { if (@rl int e = 1) return sizeof(e) + e; return 0; }
constexpr int if_cond_init() { if (@si int e = 1) return e; return 0; }
constexpr int range() { int a[2] = {1, 2}; int s = 0; for (@rr int e : a) s += sizeof(e) + e; return s; }
constexpr int switch_init() { switch (@si int e = 1; e) { default: return e; } }
constexpr int while_cond() { while (@si int e = 1) return e; return 0; }
constexpr int for_cond() { for (int k = 0; @si int e = 1;) return e; return 0; }
static_assert(for_init() == 42 && if_init() == 15 && if_cond() == 15 && if_cond_init() == 42);
static_assert(range() == 19 && switch_init() == 42 && while_cond() == 42 && for_cond() == 42);

// The tokens a token decorator receives, and its replacement.
consteval decorator_result chk(seq d) { if (d != ^^{ int i = 1 }) throw "tokens"; return keep(); }
consteval decorator_result chk_range(seq d) { if (d != ^^{ int e }) throw "tokens"; return keep(); }
consteval decorator_result rt(seq) { return replace(^^{ long i = 7 }); }
constexpr int t_for() { for (@chk int i = 1; i < 0;) {} return 1; }
constexpr int t_if() { if (@chk int i = 1; i) return 2; return 0; }
constexpr int t_cond() { if (@chk int i = 1) return 3; return 0; }
constexpr int t_range() { int a[1] = {4}; for (@chk_range int e : a) return e; return 0; }
constexpr int t_replace() { if (@rt int i = 1) return sizeof(i) + i; return 0; }
static_assert(t_for() == 1 && t_if() == 2 && t_cond() == 3 && t_range() == 4 && t_replace() == 15);

// In a template, for each specialization.
template <class T> constexpr int b_for() { for (@tg T i = 1; ;) return annotations_of(^^i).size(); }
template <class T> constexpr int b_if() { if (@tg T e = 1; true) return annotations_of(^^e).size(); return 0; }
template <class T> constexpr int b_cond() { if (@tg T e = 1) return annotations_of(^^e).size(); return 0; }
template <class T> constexpr int b_range() { T a[2] = {1, 2}; for (@tg T e : a) return annotations_of(^^e).size(); return 0; }
static_assert(b_for<int>() == 1 && b_if<int>() == 1 && b_cond<int>() == 1 && b_range<int>() == 1);

// Replaced in a template, for each specialization: the tokens are a declaration of that place, with
// the names visible there; the rest of the statement uses the replacement. A range-for variable
// replaced without an initializer is initialized with the element.
consteval decorator_result rk(info v) { return replace(^^{ long \(id(identifier_of(v))) = k + p }); }
consteval decorator_result rref(info v) { return replace(^^{ const long &\(id(identifier_of(v))) }); }
template <class T> constexpr int r_cond() { if (@rl T e = 1) return sizeof(e) + e; return 0; }
template <class T> constexpr int r_if() { if (@rl T e = 1; true) return sizeof(e) + e; return 0; }
template <class T> constexpr int r_for() { for (@rl T i = 1; ;) return sizeof(i) + i; }
template <class T> constexpr int r_range() { T a[2] = {1, 2}; int s = 0; for (@rr T e : a) s += sizeof(e) + e; return s; }
template <class T> constexpr int r_switch(int p) { int k = 10; switch (@rk T e = 1; e) { default: return sizeof(e) + e; } }
template <class T> constexpr int r_ref() { long a[2] = {1, 2}; int s = 0; for (@rref auto &e : a) s += e; return s; }
template <class T> constexpr int r_lambda() { return [](auto) { if (@rl T e = 1) return (int)sizeof(e) + (int)e; return 0; }(0); }
template <class T> constexpr int r_while() { int n = 0; while (@rl T e = n) return sizeof(e) + e; return 0; }
static_assert(r_cond<int>() == 15 && r_if<int>() == 15 && r_for<int>() == 15 && r_range<int>() == 19);
static_assert(r_switch<int>(5) == 23 && r_ref<int>() == 3 && r_lambda<int>() == 15 && r_while<int>() == 15);

// The tokens are one declaration of that place, with no terminating ';': what follows it is the
// ordinary syntax error there (user ruling 2026-12-13), in a template too.
consteval decorator_result two(info v) { return replace(^^{ long \(id(identifier_of(v))) = 7; int extra = 3 }); }
consteval decorator_result semi(info v) { return replace(^^{ long \(id(identifier_of(v))) = 7; }); }
consteval decorator_result tworr(info v) { return replace(^^{ long \(id(identifier_of(v))); int extra }); }
void n_cond() { if (@two int e = 1) {} } // expected-error {{expected ')'}}
void n_init() { if (@two int e = 1; true) {} } // expected-error {{extraneous ';' before ';'}}
void n_semi() { if (@semi int e = 1; true) {} } // expected-error {{extraneous ';' before ';'}}
void n_for() { for (@two int i = 1; ;) {} } // expected-error {{extraneous ';' before ';'}}
void n_forcond() { for (; @two int e = 1; ) {} } // expected-error {{extraneous ';' before ';'}}
void n_while() { while (@two int e = 1) {} } // expected-error {{expected ')'}}
void n_switch() { switch (@two int e = 1) {} } // expected-error {{expected ')'}}
void n_range() { long a[2] = {}; for (@tworr long e : a) {} } // expected-error {{expected ':'}}
template <class T> void t_cond() { if (@two T e = 1) {} } // expected-error {{expected ')'}}
template <class T> void t_init() { if (@semi T e = 1; true) {} } // expected-error {{extraneous ';' before ';'}}
template <class T> void t_forcond() { for (; @two T e = 1; ) {} } // expected-error {{extraneous ';' before ';'}}
template <class T> void t_range() { long a[2] = {}; for (@tworr T e : a) {} } // expected-error {{expected ':'}}
void use() { t_cond<int>(); t_init<int>(); t_forcond<int>(); t_range<long>(); }
