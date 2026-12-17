// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec 2.9: the tokens after a consteval block or a macro call
// (current_input, token_at, next_input, skip_group, tokens_between,
// queue_resume_at); gtl::take_block (17.1) and gtl::IF! (17.5) on them.

#include <meta>
#include <gtl/syntax>
#include <gtl/tokens>
using seq = std::meta::token_sequence;
using namespace std::meta;

// The next token; at the closing bracket around the call, the end.
consteval seq peek_impl(seq, seq) {
  token t = token_at(current_input());
  return t.is_empty() ? ^^{ "end" } : ^^{ "more" };
}
consteval peek!(...) = peek_impl;
constexpr const char *a = peek!();
static_assert(a[0] == 'm');
static_assert((peek!())[0] == 'e');

// A helper the implementation calls reads the same input.
consteval bool next_is_semi() { return token_at(current_input()).is(";"); }
consteval seq semi_impl(seq, seq) { return next_is_semi() ? ^^{ 1 } : ^^{ 0 }; }
consteval semi!(...) = semi_impl;
constexpr int s1 = semi!();
static_assert(s1 == 1);

// A default member initializer is parsed after its class: its input ends
// with the token written after it, which the class's parse has read.
struct S { const char *a = peek!(); int b = semi!(); };
static_assert(S{}.a[0] == 'm' && S{}.b == 1);
consteval seq eat_impl(seq, seq) {
  queue_resume_at(next_input(current_input()));
  return ^^{ 1 };
}
consteval eat!(...) = eat_impl;
struct Y { int y = eat!() 99; };
static_assert(Y{}.y == 1);

// A block after the call (gtl::take_block).
consteval seq twice_impl(seq, seq) {
  auto [body, found] = gtl::take_block();
  if (!found)
    throw "twice!: a block must follow";
  return ^^{ { \(body) \(body) } };
}
consteval twice!(...) = twice_impl;
constexpr int run_twice() {
  int n = 0;
  twice!() { ++n; }
  return n;
}
static_assert(run_twice() == 2);
// In a member function body, which is parsed after the class.
struct Q {
  constexpr int f() const {
    int n = 0;
    twice!() { n += 2; }
    return n;
  }
};
static_assert(Q{}.f() == 4);
// A macro without '!' reads its input as the preprocessor lexes it.
consteval seq tw_impl(seq, seq) {
  auto [body, found] = gtl::take_block();
  return found ? ^^{ { \(body) \(body) \(body) } } : ^^{ ; };
}
consteval THRICE(...) = tw_impl;
constexpr int run_thrice() {
  int n = 0;
  THRICE { ++n; }
  THRICE;
  return n;
}
static_assert(run_thrice() == 3);

// skip_group and tokens_between.
consteval seq group_impl(seq, seq) {
  info p = current_input();
  info e = skip_group(p);
  queue_resume_at(e);
  return ^^{ \(reflect_constant(int(tokens_between(p, e).size()))) };
}
consteval group!(...) = group_impl;
static_assert(group!() [1, 2, 3] == 7);

// A consteval block removes the declaration after it and puts its own.
consteval {
  info q = current_input();
  while (!token_at(q).is(";"))
    q = next_input(q);
  queue_resume_at(next_input(q));
  queue_injection(^^{ constexpr int replaced = 3; });
}
constexpr int removed = 2;
static_assert(replaced == 3 && !gtl::declared!(removed));

// After '@' without brackets the input begins with the parser's current
// token: queue_resume_at removes it too.
consteval seq drop2_impl(seq, seq) {
  queue_resume_at(next_input(next_input(current_input())));
  return ^^{ constexpr };
}
consteval drop2!(...) = drop2_impl;
@drop2 junk junk int dropped = 5;
static_assert(dropped == 5);
consteval seq drop1_impl(seq, seq) {
  queue_resume_at(next_input(current_input()));
  return ^^{};
}
consteval drop1!(...) = drop1_impl;
struct DropIn { @drop1 junk int d = 6; };
static_assert(DropIn{}.d == 6);

// Macros without '!' are read as their names, and expanded afterwards.
consteval seq bit_impl(seq, seq) { return ^^{ 0x4000 }; }
consteval GLBIT(...) = bit_impl;
consteval seq first_impl(seq, seq) {
  return token_at(current_input()).is("GLBIT") ? ^^{ 1 + } : ^^{ 0 + };
}
consteval first!(...) = first_impl;
static_assert(first!() GLBIT == 0x4001);

// gtl::IF!: ELIF and ELSE are words it reads.
using gtl::IF;
constexpr int version = 46;
IF!(version >= 46) {
  constexpr int path = 1;
} ELIF!(version >= 30) {
  constexpr int path = 2;
} ELSE! {
  constexpr int path = 3;
}
static_assert(path == 1);
gtl::IF!(version < 10) { this is not parsed (at all) } ELSE!() { constexpr int other = 4; }
static_assert(other == 4);
IF!(false) { int none; }
constexpr int after_if = GLBIT;
static_assert(after_if == 0x4000);
constexpr int in_function() {
  int r = 0;
  IF!(version == 46) { r = 46; } ELSE! { r = -1; }
  return r;
}
static_assert(in_function() == 46);

// Errors.
IF!(true) constexpr int bad = 1; // expected-error {{expansion of macro 'IF!' is not a constant expression}}
consteval { // expected-error {{could not evaluate consteval block}}
  queue_resume_at(next_input(next_input(next_input(current_input()))));
}
struct U { int u; };
consteval { // expected-error {{could not evaluate consteval block}}
  queue_resume_at(skip_group(current_input()));
}
struct V {};
consteval seq past_impl(seq, seq) {
  return token_at(next_input(current_input())).is_empty() ? ^^{ 1 } : ^^{ 2 };
}
consteval past!(...) = past_impl;
struct W { int w = past!(); }; // expected-error {{expansion of macro 'past!' is not a constant expression}}
struct X { int x = eat!(); }; // expected-error {{expansion of macro 'eat!' is not a constant expression}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
