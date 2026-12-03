// Converted from gcc/testsuite/g++.dg/token-injection/inject-diag-chain.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §2.11 — the note chain for nested injections, for member function bodies parsed late, and for injections into a namespace

#include <meta>

// An injection made by a consteval block that was itself injected: one note
// per level, innermost first.
// clang: errors in injected tokens are reported at the injection site (the
// spelling is an "expanded from here" note); Clang's wording.
// The inner site is itself in injected tokens: both notes are at the outer one.
constexpr auto inner = ^^{ int a = undeclared_a; };
struct S {
  consteval {
    queue_injection(^^{					// expected-note 2 {{in token sequence injected here}} expected-error {{use of undeclared identifier 'undeclared_a'}}
      consteval { queue_injection(inner); }
    });
  }
};

// The body of an injected member function is parsed when the class is
// complete, after the injection itself is over.
struct L {
  consteval {
    queue_injection(^^{					// expected-note {{in token sequence injected here}} expected-error {{use of undeclared identifier 'undeclared_b'}} expected-error {{use of undeclared identifier 'undeclared_c'}} expected-error {{use of undeclared identifier 'undeclared_d'}}
      int f() { return undeclared_b; }
      int g(int x = undeclared_c);
      int m = undeclared_d;
    });
  }
};

// Into a namespace, from a function body.
namespace N {}
void h() {
  consteval {
    queue_injection(^^N, ^^{ int v = undeclared_e; });	// expected-error {{use of undeclared identifier 'undeclared_e'}}
    // expected-note@-1 {{in token sequence injected here}}
    queue_injection(^^{ undeclared_f(); });		// expected-error {{use of undeclared identifier 'undeclared_f'}}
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
