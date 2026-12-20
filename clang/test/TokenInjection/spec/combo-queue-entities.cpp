// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Combinations, spec 8.1 / 13.2 / 13.3 / 11 on functions, variables and
// members: the three kinds mixed, then() across kinds, replace and discard in
// the middle of the queue, hooks for moments that have passed.
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

// Each info decorator annotates the entity with its number; the order of the
// annotations is the order in which they ran.
template <int N> consteval decorator_result nb(info e) {
  annotate(e, reflect_constant(N));
  return keep();
}
consteval int at(info e, int k) {
  return extract<int>(annotations_of(e)[k]);
}
consteval int count(info e) { return annotations_of(e).size(); }

@std::meta::macro consteval seq put3(seq, seq) { return ^^{ @nb<3> }; }

// ---- functions -----------------------------------------------------------

// A token decorator rewrites the body; info decorators run on the result.
consteval decorator_result body2(seq decl) {
  if (decl != ^^{ constexpr int f1() { return 1; } }) throw 1;
  return replace(^^{ constexpr int f1() { return 2; } });
}
@nb<1> @body2 @put3 constexpr int f1() { return 1; }
static_assert(f1() == 2);
static_assert(count(^^f1) == 2 && at(^^f1, 0) == 1 && at(^^f1, 1) == 3);

// An info decorator brings in a token decorator: it gets the function as
// written, body included, and replaces it (the body has not been parsed).
consteval decorator_result body3(seq decl) {
  if (decl != ^^{ constexpr int f2() { return 1; } }) throw 2;
  return replace(^^{ constexpr int f2() { return 3; } });
}
consteval decorator_result late_f(info) { return then(^^body3); }
@late_f @nb<1> constexpr int f2() { return 1; }
static_assert(f2() == 3);
// nb<1> runs on the new function (11.2).
static_assert(count(^^f2) == 1 && at(^^f2, 0) == 1);

// Declaration only, with all three kinds.
consteval decorator_result add_noexcept(seq decl) {
  if (decl != ^^{ int f3(); }) throw 3;
  return replace(^^{ int f3() noexcept; });
}
@nb<1> @add_noexcept @put3 int f3();
static_assert(noexcept(f3()));
static_assert(count(^^f3) == 2);

// on_definition attached by a token decorator applies once the declaration
// is parsed, and runs at the later definition.
consteval void def_seen(info f) { annotate(f, reflect_constant(9)); }
consteval decorator_result tdef(seq) { return on_definition(^^def_seen); }
@tdef int f4();
int f4() { return 0; }
static_assert(count(^^f4) == 1 && at(^^f4, 0) == 9);

// on_finalize of a function returns on_definition: that moment has passed
// (the function has its definition), so it runs at once.
consteval decorator_result fin_def(info) { return on_definition(^^def_seen); }
consteval decorator_result fdf(info) { return on_finalize(^^fin_def); }
@fdf int f5() { return 0; }
static_assert(count(^^f5) == 1 && at(^^f5, 0) == 9);

// discard of a function in the middle; the later ones still run, then the
// name is free again.
consteval decorator_result dis(info) { return discard(); }
consteval decorator_result keep_f(info f) {
  return define_outside(^^{ consteval info old_f6() { return \(reflect_constant(f)); } });
}
@dis @nb<2> @keep_f constexpr int f6() { return 6; }
int f6(int);                         // the name is free: a new function
static_assert(count(old_f6()) == 1 && [:old_f6():]() == 6);

// ---- variables ------------------------------------------------------------

consteval decorator_result v_two(seq decl) {
  if (decl != ^^{ constexpr int v1 = 1; }) throw 4;
  return replace(^^{ constexpr int v1 = 2; });
}
@nb<1> @v_two @put3 constexpr int v1 = 1;
static_assert(v1 == 2 && count(^^v1) == 2);

// info -> token on a variable: the initializer has not been parsed yet, the
// variable may be replaced by one of another type.
consteval decorator_result v_long(seq decl) {
  if (decl != ^^{ int v2 = 1; }) throw 5;
  return replace(^^{ long v2 = 3; });
}
consteval decorator_result late_v(info) { return then(^^v_long); }
@late_v int v2 = 1;
static_assert(__is_same(decltype(v2), long));

// on_finalize of a variable returns on_finalize: passed, so it runs at once.
consteval void fin2(info v) { annotate(v, reflect_constant(8)); }
consteval decorator_result fin1(info) { return on_finalize(^^fin2); }
consteval decorator_result vf(info) { return on_finalize(^^fin1); }
@vf int v3 = 1;
static_assert(count(^^v3) == 1 && at(^^v3, 0) == 8);

// ---- members ---------------------------------------------------------------

consteval void cls_note(info c) { annotate(c, reflect_constant(5)); }
consteval decorator_result mc(info) { return on_class_completing(^^cls_note); }
// A member's token decorator turns a data member into a static one.
consteval decorator_result to_static(seq decl) {
  return replace(^^{ static constexpr int \(decl) });
}
struct M1 {
  @nb<1> @to_static @put3 x = 4;
};
static_assert(M1::x == 4 && count(^^M1::x) == 2);

// An info member decorator brings in a token decorator that replaces the
// member; then() and on_class_completing from the same result.
consteval decorator_result m_rep(seq decl) {
  if (decl != ^^{ int y; }) throw 6;
  return replace(^^{ static constexpr int y = 7; });
}
consteval decorator_result late_m(info) { return then(^^m_rep).with_next(on_class_completing(^^cls_note)); }
struct M2 {
  @late_m int y;
};
static_assert(M2::y == 7 && count(^^M2) == 1);

// A member function: token, macro and info; the body is replaced.
struct M3 {
  @nb<1> @body2 @put3 constexpr int f1() { return 1; }
};
static_assert(M3{}.f1() == 2 && count(^^M3::f1) == 2);

// A member decorator's on_finalize brings in on_class_completing: that
// moment has passed (the class is complete), so it runs at once, and may
// only add what 15.1 allows.
consteval void add_static(info c) {
  queue_injection(c, ^^{ static constexpr int late_s = 1; });
}
consteval decorator_result mcl(info) { return on_class_completing(^^add_static); }
consteval decorator_result mfin(info) { return on_finalize(^^mcl); }
struct M4 {
  @mfin int z;
};
static_assert(M4::late_s == 1);

// The same, adding a non-static data member: an error (15.1).
consteval void add_field(info c) { queue_injection(c, ^^{ int extra; }); }
consteval decorator_result mcl2(info) { return on_class_completing(^^add_field); }
consteval decorator_result mfin2(info) { return on_finalize(^^mcl2); }
struct M5 {
  @mfin2 int z; // expected-error {{non-static data member}}
};

// A member decorator may not replace its class (8.4): only add to it.
consteval decorator_result rep_cls(info m) {
  return then(^^m_rep);
}
// Discarding a member function in the middle of the queue.
struct M6 {
  @dis @nb<2> int g() { return 1; }
  int g(int);
};
static_assert(members_of(^^M6, access_context::unchecked()).size() > 0);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
