// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
//
// A macro call may stand where an unevaluated string literal is read: the
// message of a static_assert, of [[deprecated]] and [[nodiscard]], and of a
// deleted function. The call is expanded before the string is looked for.
#include <meta>
using seq = std::meta::token_sequence;

consteval seq msg_impl(seq, seq) { return ^^{ "text" }; }
consteval msg!(...) = msg_impl;
consteval seq two_impl(seq, seq) { return ^^{ "one " "two" }; }
consteval two!(...) = two_impl;
// A call that leaves another call.
consteval seq outer_impl(seq, seq) { return ^^{ msg!() }; }
consteval outer!(...) = outer_impl;

static_assert(true, msg!());
static_assert(false, msg!());        // expected-error {{static assertion failed: text}}
static_assert(false, two!());        // expected-error {{static assertion failed: one two}}
static_assert(false, outer!());      // expected-error {{static assertion failed: text}}
static_assert(false, msg!() " more"); // expected-error {{static assertion failed: text more}}

[[deprecated(msg!())]] int old_fn(); // expected-note {{'old_fn' has been explicitly marked deprecated here}}
[[nodiscard(msg!())]] int checked();
[[deprecated((msg!()))]] int old_paren(); // expected-note {{'old_paren' has been explicitly marked deprecated here}}
void gone() = delete(msg!());        // expected-note {{candidate function has been explicitly deleted}}

void use() {
  old_fn();    // expected-warning {{'old_fn' is deprecated: text}}
  checked();   // expected-warning {{ignoring return value of function declared with 'nodiscard' attribute: text}}
  old_paren(); // expected-warning {{'old_paren' is deprecated: text}}
  gone();      // expected-error {{call to deleted function 'gone': text}}
}
