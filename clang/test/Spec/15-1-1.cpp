// recon/spec/behavior.md 15.1, example 2: a complete class can still get
// members, from anywhere, of the kinds the table allows.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <meta>
using namespace std::meta;

consteval void late(info c) {
  queue_injection(c, ^^{
    static int s2;
    int g() { return 1; }
    friend bool operator==(const \(c)&, const \(c)&) { return true; }
  });
}
consteval decorator_result d(info) { return on_finalize(^^late); }

@d struct F { int x; };              // OK: F gets s2, g and operator==
int use(F a, F b) { return F::s2 + a.g() + (a == b); }

consteval { queue_injection(^^F, ^^{ void more(); }); }   // OK: from anywhere
consteval { queue_injection(^^F, ^^{ int y; }); }         // expected-error {{cannot add a non-static data member to the complete class 'F'}}
// expected-note@*:* 0+ {{}}
