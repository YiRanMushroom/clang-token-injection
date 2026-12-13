// recon/spec/behavior.md 2.2 (SPEC-FE-REVIEW-1213): a class as the first argument of queue_injection in
// code the class's decorators set going: the hooks they attach (on_finalize, on_class_completing), also
// those of its members' decorators.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
// 2.2: a class as the first argument of queue_injection, in a hook its decorators attached.
consteval void fin(info c) { queue_injection(c, ^^{ static constexpr int late = 3; }); }
consteval decorator_result d(info) { return on_finalize(^^fin); }
@d struct S { int a; };
static_assert(S::late == 3);
// The same from a hook a member's decorator attached.
consteval void fin_m(info m) { queue_injection(parent_of(m), ^^{ static constexpr int from_member() { return 4; } }); }
consteval decorator_result dm(info) { return on_finalize(^^fin_m); }
struct T { @dm int x; };
static_assert(T::from_member() == 4);
// on_class_completing, before the class is complete.
consteval void comp(info c) { queue_injection(c, ^^{ int added_member; }); }
consteval decorator_result dc(info) { return on_class_completing(^^comp); }
@dc struct U { int a; };
static_assert(sizeof(U) == 2 * sizeof(int));
// Not from code the class's decorators did not set going.
struct V { };
consteval { queue_injection(^^V, ^^{ static constexpr int no = 1; }); }  // expected-error {{'V' is complete; only its own decorators can still add to it}}
