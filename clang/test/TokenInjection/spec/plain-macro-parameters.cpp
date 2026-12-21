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

// The receiver form: obj.name(...), tried before the members.
consteval seq size_impl(seq self, seq a) { return ^^{ (500 + \(reflect_constant(a.size()))) }; }
namespace lib {
struct S { int n; constexpr int size() const { return n; } constexpr int cap() const { return 7; } constexpr int width() const { return 8; } };
// Found through the receiver's type.
consteval width(this const S &self) = size_impl;
}
using lib::S;
consteval size(this const S &self) = size_impl;
consteval size(this const S &self, int extra) = clear2_impl;
// A name whose declarations are all receiver forms is a call only after '.'
// or '->': elsewhere it is an ordinary identifier.
struct T { constexpr int size() const { return 1; } };
int size = 0;                           // expected-error {{redefinition of 'size' as different kind of symbol}} expected-note@-4 {{previous definition is here}}

constexpr S s{3};
constexpr T t;
static_assert(s.size() == 502);         // the macro: it accepts an S; gets ( )
static_assert(s.size(4) == 203);        // the overload with an int
static_assert((&s)->size() == 3);      // the receiver is &s, a pointer: the member
static_assert(s.cap() == 7);            // no macro cap: the member
static_assert(t.size() == 1);           // no size accepts a T: the member
static_assert(s.width() == 502);        // through lib::S
int e = size(s);                        // expected-error {{'size' is declared only for calls with a receiver}}

// In a template, a receiver whose type depends on a template parameter makes
// the call wait for the instantiation: the macros visible at the definition
// and those found through the known type are tried before the member.
template <class U> constexpr int g(const U &u) { return u.size(); }
static_assert(g(s) == 502);             // size accepts an S
static_assert(g(t) == 1);               // no size accepts a T: the member
template <class U> constexpr int g2(const U &u) { return u.size(4); }
static_assert(g2(s) == 203);            // the overload with an int; gets ( 4 )
template <class U> constexpr int h(const U &u) { return u.width(); }
static_assert(h(s) == 502);             // through lib::S, known at the instantiation
template <class U> constexpr int k(const U &u) { return u.cap(); }
static_assert(k(s) == 7);               // no macro cap
template <class U> constexpr int bare(const U &u) { return u.size; }
static_assert(bare(s) == 500);          // no '(' after the name: no arguments

// A receiver of the class being defined waits too.
consteval seq tag_impl(seq self, seq a) { return ^^{ 600 }; }
consteval tag(this ...) = tag_impl;     // accepts any receiver
template <class X> struct CI {
  constexpr int tag() const { return 9; }
  constexpr int viaThis() const { return this->tag(); }   // the macro: the receiver is this
  constexpr int viaObj() const { return (*this).tag(); }
};
static_assert(CI<int>{}.viaThis() == 600 && CI<int>{}.viaObj() == 600);

// The arguments of a waiting call are expressions, as an operator's operands.
template <class U> constexpr int ty(const U &u) {
  return u.size(int);   // expected-error {{a type as an argument of a call of the macro 'size' declared without '!' whose receiver depends on a template parameter is not implemented yet}}
}
