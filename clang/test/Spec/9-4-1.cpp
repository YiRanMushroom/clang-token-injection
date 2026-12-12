// recon/spec/behavior.md 9.4, example 1: on_class_completing, returned by the decorator of a
// member, runs its function on the class at the closing brace, while the class is still open.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;

// Test scaffolding: a record of what ran, in order.
struct Log { };
consteval void log(int code) { annotate(^^Log, reflect_constant(code), true); }
consteval int runs() { return annotations_of(^^Log).size(); }
consteval int entry(int i) { return extract<int>(annotations_of(^^Log)[i]); }

// In place of the example's comment, check records what it sees: 1000 when the class is S, plus
// 100 when it is open, plus 10 when it is not complete, plus the number of its data members.
consteval void check(info cls) { /* cls is open */
  log(1000 * (identifier_of(cls) == "S") + 100 * is_open(cls) + 10 * !is_complete_type(cls) +
      nonstatic_data_members_of(cls, access_context::unchecked()).size());
}
consteval decorator_result m(info) { return on_class_completing(^^check); }

struct S {
  @m int a;
  @m int b;
  static_assert(runs() == 0);    // not before the closing brace
};                               // at this }: check(^^S) twice, in member order; then S is completed
static_assert(runs() == 2 && entry(0) == 1112 && entry(1) == 1112);
static_assert(is_complete_type(^^S));

// "in member order": the two runs above are the same call, so the same class again with one hook
// per member (21 for the first member, 22 for the second).
consteval void check1(info cls) { log(21); }
consteval void check2(info cls) { log(22); }
consteval decorator_result m1(info) { return on_class_completing(^^check1); }
consteval decorator_result m2(info) { return on_class_completing(^^check2); }
struct S2 {
  @m1 int a;
  @m2 int b;
};
static_assert(runs() == 4 && entry(2) == 21 && entry(3) == 22);
