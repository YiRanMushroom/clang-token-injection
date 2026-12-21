// Spec 3.10: a macro declared without '!' takes the parameters of 3.4, and
// declarations of one name overload each other. The call's arguments are the
// bracketed group after the name; with no '(' after it the call has none. The
// implementation receives the bracketed group, the brackets included, or
// nothing.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s

#include <meta>
using seq = std::meta::token_sequence;
using std::meta::reflect_constant;

// What each implementation returns: its number and how many tokens it got.
consteval seq clear_impl(seq, seq a) { return ^^{ (100 + \(reflect_constant(a.size()))) }; }
consteval seq clear2_impl(seq, seq a) { return ^^{ (200 + \(reflect_constant(a.size()))) }; }
consteval seq lines_impl(seq, seq a) { return ^^{ (300 + \(reflect_constant(a.size()))) }; }
consteval seq any_impl(seq, seq a) { return ^^{ (400 + \(reflect_constant(a.size()))) }; }

constexpr unsigned GL_COLOR_BUFFER_BIT = 0x4000;
constexpr unsigned bits = 1;

consteval glClear(unsigned mask) = clear_impl;
consteval glClear(unsigned mask, int extra) = clear2_impl;
consteval GL_LINES() = lines_impl;

static_assert(glClear(GL_COLOR_BUFFER_BIT) == 103);   // clear_impl: ( GL_COLOR_BUFFER_BIT )
static_assert(glClear(bits, 1) == 205);               // clear2_impl: ( bits , 1 )
static_assert(GL_LINES == 300);                       // no '(' follows: no arguments, nothing passed
static_assert(GL_LINES() == 302);                     // ( )
static_assert(GL_LINES!() == 302);                    // the ! form calls the same macro
static_assert(glClear!(bits) == 103);
int c = GL_LINES(1);                                  // expected-error {{no matching macro for call to 'GL_LINES'}} expected-note@24 {{requires 0 arguments, but 1 was provided}}

// '...' last: the rest is not looked at.
consteval logp(int level, ...) = any_impl;
static_assert(logp(1, x y z) == 407);
int d = logp("a");                                    // expected-error {{no matching macro for call to 'logp'}} expected-note@35 {{no known conversion}}

// Qualified, and in a function body and an initializer.
namespace gl {
consteval scale(int) = clear_impl;
consteval scale(double) = clear2_impl;
}
static_assert(gl::scale(2) == 103 && gl::scale(2.5) == 203);
constexpr int f() { return GL_LINES + glClear(bits); }
static_assert(f() == 403);

// Anything else of the name in the same scope is still an error.
int dupl;                                             // expected-note {{previous}}
consteval dupl(int) = clear_impl;                     // expected-error {{redefinition of 'dupl'}}

// The receiver form is not implemented yet.
struct S { int n; };
consteval size(this const S &self) = clear_impl;      // expected-error {{a macro declared without '!' with a 'this' parameter is not implemented yet}}
