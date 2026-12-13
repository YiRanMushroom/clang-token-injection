// Spec 2.6: the error for a (consteval { }) block of a template that depends on
// a template parameter names the expression, also when the block comes from
// injected tokens (no source text; a token spliced in by \( ) has the location
// of the splice): as it is spelled, and the entity that depends.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;

consteval int use(info) { return 0; }

// A decorator of a class template injects the block, the class's name spliced in.
consteval decorator_result obj(info cls) {
  token_sequence self = ^^{ ^^\(id(identifier_of(cls))) };
  return add_members(^^{ (consteval { (void)use(\(self)); }) });
}
@obj template <class T> struct History { };   // expected-error {{'^^History' is not a constant expression: 'History' depends on a template parameter}}

// A block injected by a block, written in one token literal.
template <class T> struct Plain {
  (consteval { queue_injection(^^{ (consteval { (void)use(^^Plain); }) }); })   // expected-error {{'^^Plain' is not a constant expression: 'Plain' depends on a template parameter}}
};

// A template parameter keeps its reason.
template <class T> struct Param {
  (consteval { queue_injection(^^{ (consteval { (void)use(^^T); }) }); })   // expected-error {{'^^T' is not a constant expression: 'T' is a template parameter}}
};
