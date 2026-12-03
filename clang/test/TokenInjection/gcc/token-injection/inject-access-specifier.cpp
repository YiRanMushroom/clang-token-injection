// Converted from gcc/testsuite/g++.dg/token-injection/inject-access-specifier.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §2.5 — access specifiers in injected tokens stay in effect after the injection
// The paper injects `public:` at the head of member sequences (§2.5, §2.7,
// §2.8, §2.9): the label behaves exactly as if written in place.

#include <meta>

struct S {
  consteval {
    queue_injection(^^{ private: int secret = 1; });
  }
  int also_private = 2;
public:
  int visible = 3;
};

S s;
int a = s.visible;
int b = s.secret;         // expected-error {{}}
int c = s.also_private;   // expected-error {{}}

// The paper's form: a class whose default access is private, members injected
// after `public:`.
class K {
  int hidden = 0;
  consteval {
    queue_injection(^^{
    public:
      int shown = 1;
    });
  }
};
K k;
int d = k.shown;
int e = k.hidden;         // expected-error {{}}
