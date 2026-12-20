// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s

// A (consteval { }) after a call's name: the '(' opens the construct, not the
// call, and is_well_formed in such a block checks the expression the block
// becomes, at namespace scope, in a function and in a template.

#include <meta>
using namespace std::meta;

constexpr bool ns_expr = (consteval {
  queue_injection(is_well_formed(^^{ 3 + 4 }) ? ^^{ true } : ^^{ false });
});
static_assert(ns_expr);
constexpr bool ns_decl = (consteval {
  queue_injection(is_well_formed(^^{ int y; }) ? ^^{ true } : ^^{ false });
});
static_assert(!ns_decl);

int take(int x) { return x; } // expected-note {{candidate function}}

// Reads as g (1).
int arg = take(consteval { queue_injection(^^{ (1) }); });
// Reads as g 1.
int bad = take(consteval { queue_injection(^^{ 1 }); }); // expected-error {{does not match required type}} expected-error {{expected ';' after top level declarator}}

int f(int p) {
  int loc = 2;
  constexpr bool a = (consteval {
    queue_injection(is_well_formed(^^{ int y; }) ? ^^{ true } : ^^{ false });
  });
  static_assert(!a);
  constexpr bool b = (consteval {
    queue_injection(is_well_formed(^^{ 3 + 4 }) ? ^^{ true } : ^^{ false });
  });
  static_assert(b);
  // A part of an expression.
  constexpr bool c = (consteval {
    queue_injection(is_well_formed(^^{ 3 + }) ? ^^{ true } : ^^{ false });
  });
  static_assert(c);
  // A block that is a statement still checks statements.
  consteval {
    if (!is_well_formed(^^{ int y; }))
      throw 1;
  }
  return take(consteval { queue_injection(^^{ (loc + p) }); });
}

template <class T> int tf(T t) {
  constexpr bool e = (consteval {
    queue_injection(is_well_formed(^^{ int y; }) ? ^^{ true } : ^^{ false });
  });
  static_assert(!e);
  return take(consteval { queue_injection(^^{ (t) }); });
}
int u = tf(1);
