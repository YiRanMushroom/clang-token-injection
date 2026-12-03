// Converted from gcc/testsuite/g++.dg/token-injection/inject-diag-chain.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §2.11 — the note chain for nested injections, for member function bodies parsed late, and for injections into a namespace

#include <meta>

// An injection made by a consteval block that was itself injected: one note
// per level, innermost first.
constexpr auto inner = ^^{ int a = undeclared_a; };	// expected-error {{'undeclared_a' was not declared}}
struct S {
  consteval {
    queue_injection(^^{					// expected-note {{in token sequence injected here}}
      consteval { queue_injection(inner); }		// expected-note {{in token sequence injected here}}
    });
  }
};

// The body of an injected member function is parsed when the class is
// complete, after the injection itself is over.
struct L {
  consteval {
    queue_injection(^^{					// expected-note {{in token sequence injected here}}
      int f() { return undeclared_b; }			// expected-error {{'undeclared_b' was not declared}}
      int g(int x = undeclared_c);			// expected-error {{'undeclared_c' was not declared}}
      int m = undeclared_d;				// expected-error {{'undeclared_d' was not declared}}
    });
  }
};

// Into a namespace, from a function body.
namespace N {}
void h() {
  consteval {
    queue_injection(^^N, ^^{ int v = undeclared_e; });	// expected-error {{'undeclared_e' was not declared}}
    // expected-note@-1 {{in token sequence injected here}}
    queue_injection(^^{ undeclared_f(); });		// expected-error {{'undeclared_f' was not declared}}
    // expected-note@-1 {{in token sequence injected here}}
  }
}

// Each injection must be complete declarations or statements: the next
// injection does not continue the previous one.
namespace V {
  consteval {
    queue_injection(^^{ int w = 1 });			// expected-error {{expected}}
    // expected-note@-1 {{in token sequence injected here}}
    queue_injection(^^{ ; });
  }
}
