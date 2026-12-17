// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec 8.1: the queue of a declaration, and entries for a moment that has
// passed.
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

// Order: tokens first, then info; then(d) right after the one that brought
// it in; one of an earlier kind runs before what was still waiting.
consteval decorator_result t(seq decl);
consteval decorator_result a(info c) {
  return add_members(^^{ static constexpr int a_at = \(reflect_constant(static_data_members_of(c, access_context::unchecked()).size())); }).with_next(then(^^t));
}
consteval decorator_result t(seq decl) {
  // The declaration as it is now: with the member a added (b195062).
  if (decl == ^^{ struct S { }; }) throw 1;
  return add_members(^^{ static constexpr int t_at = 0; });
}
consteval decorator_result b(info c) {
  return add_members(^^{ static constexpr int b_at = \(reflect_constant(static_data_members_of(c, access_context::unchecked()).size())); });
}
@a @b struct S { };
static_assert(S::a_at == 0 && S::b_at == 2);

// A token decorator brings in an info decorator: it takes the place right
// after it, before the info decorators written after it.
consteval decorator_result first(info c) {
  return add_members(^^{ static constexpr int first_at = \(reflect_constant(static_data_members_of(c, access_context::unchecked()).size())); });
}
consteval decorator_result brings(seq) { return then(^^first); }
@b @brings struct S2 { };
static_assert(S2::b_at == 0 && S2::first_at == 1);
@brings @b struct S3 { };
static_assert(S3::first_at == 0 && S3::b_at == 1);

// A replacement may carry a token decorator (11.4).
consteval decorator_result strip_final(seq decl) {
  if (decl != ^^{ struct Z final { }; }) throw 1;
  return replace(^^{ struct Z { }; });
}
consteval decorator_result late2(info) { return replace(^^{ @strip_final struct Z final { }; }); }
@late2 struct Z { };
static_assert(!__is_final(Z));

// 13.2: an info decorator brings in a token decorator.
consteval decorator_result strip_final2(seq decl) {
  if (decl != ^^{ struct Player final { }; }) throw 1;
  return replace(^^{ struct Player { }; });
}
consteval decorator_result late(info) { return then(^^strip_final2); }
@late struct Player final { };
static_assert(!__is_final(Player));

// A hook for a moment that has passed runs at once.
consteval void completed(info c) { if (!is_complete_type(c)) throw 1; }
consteval decorator_result fin1(info) { return on_class_completing(^^completed); }
consteval decorator_result d1(info) { return on_finalize(^^fin1); }
@d1 struct A1 { int x; };
consteval decorator_result m3(info) { return on_finalize(^^fin1); }
struct A3 { @m3 int x; };

consteval decorator_result helper(info c) { return define_outside(^^{ int a4_done; }); }
consteval decorator_result fin4(info) { return on_class_completing(^^helper); }
consteval decorator_result d4(info) { return on_finalize(^^fin4); }
@d4 struct A4 { };
int a4 = a4_done;

// ... under the limit of a complete class (chapter 15).
consteval decorator_result grow(info) { return add_members(^^{ int extra; }); }
consteval decorator_result fin5(info) { return on_class_completing(^^grow); }
consteval decorator_result d5(info) { return on_finalize(^^fin5); }
@d5 struct A5 { int x; };                            // expected-error {{non-static data member}}

// on_class_completing from the decorator of a member defined outside its
// complete class.
struct A6 { int f(); };
consteval decorator_result helper2(info);
consteval decorator_result m6(info) { return on_class_completing(^^helper2); }
consteval decorator_result helper2(info c) { return add_members(^^{ static int a6_static(); }); }
@m6 int A6::f() { return 1; }
int (*a6)() = &A6::a6_static;

// on_finalize from on_finalize; on_definition of a defined entity.
consteval decorator_result fin7b(info) { return define_outside(^^{ int a7_done; }); }
consteval decorator_result fin7(info) { return on_finalize(^^fin7b); }
consteval decorator_result d7(info) { return on_finalize(^^fin7); }
@d7 struct A7 { };
int a7 = a7_done;

consteval void late_def(info c) { queue_injection(c, ^^{ int g() { return 1; } }); }
consteval decorator_result ddef(info) { return on_definition(^^late_def); }
@ddef struct G { int x; };
int u() { return G{}.g(); }

// on_derived attached late, by on_finalize: later derived classes get it.
consteval decorator_result reg(info) { return add_members(^^{ static constexpr bool registered = true; }); }
consteval decorator_result fin8(info) { return on_derived(^^reg); }
consteval decorator_result d8(info) { return on_finalize(^^fin8); }
@d8 struct B8 { };
struct D8 : B8 { };
static_assert(D8::registered);

// A settled entity cannot be replaced.
consteval decorator_result rep(info c) { return replace(^^{ struct H { }; }); }
consteval decorator_result d9(info) { return on_finalize(^^rep); }
@d9 struct H { };                                    // expected-error {{cannot return 'replace'}}

// then from a hook of the work queue: runs next, on the class.
consteval decorator_result next_hook(info c) { return add_members(^^{ int from_then = 4; }); }
consteval decorator_result first_hook(info c) { return then(^^next_hook); }
consteval decorator_result m10(info) { return on_class_completing(^^first_hook); }
struct A10 { @m10 int x; };
static_assert(A10{}.from_then == 4);

// replace from a hook: only the entity's own decorator replaces (11.3).
consteval decorator_result rep_hook(info c) { return replace(^^{ struct A11 { }; }); }
consteval decorator_result m11(info) { return on_class_completing(^^rep_hook); }
struct A11 { @m11 int x; };                          // expected-error@* {{'replace' may be returned only by a decorator of the entity itself}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
