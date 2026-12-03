// Converted from gcc/testsuite/g++.dg/token-injection/immediate-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// project extension (milestones-r1.md M4) — errors in tokens given to immediate_injection: reported at the literal with a note at the call; what the rest of the block does afterwards
// PROJECT DESIGN (milestones-r1.md M4).  Diagnostics follow §2.11 as for
// queued injection (m3/inject-ill-formed.C): the error points into the
// literal, a note names the injecting call.

#include <meta>

namespace syntax {
  consteval {
    std::meta::immediate_injection(^^{ int = ; });
//
  }
}

namespace semantic {
  consteval {
    std::meta::immediate_injection(^^{ constexpr int v = undeclared; });
    std::meta::immediate_injection(^^{ constexpr int ok = 1; });
    std::meta::immediate_injection(^^{ constexpr int ok = 2; });
  }
}

// Tokens built elsewhere: the error is where the tokens were written.
consteval auto bad_decl() -> std::meta::token_sequence {
  return ^^{ struct Half { int a; };  int Half::missing = 0; };
}
namespace built { consteval { std::meta::immediate_injection(bad_decl()); } }

// Each call must be complete on its own: an immediate injection cannot
// leave a construct open for the next call (with a queue one can at least
// ask the question, m3/inject-partial-pieces.C; here there is no "later").
namespace partial {
  consteval {
    std::meta::immediate_injection(^^{ constexpr int a = });
    std::meta::immediate_injection(^^{ 1; });
  }
}

// Wrong kind of construct for the place.
struct Cls {
  consteval { std::meta::immediate_injection(^^{ namespace n { } }); }
  consteval { std::meta::immediate_injection(^^{ return; }); }
};
void fn() {
  consteval { std::meta::immediate_injection(^^{ public: }); }
}

// DECISION NEEDED: after an error in immediately injected tokens, does the consteval block go on?
// The call cannot return a status (it is void) and the error is an ordinary
// compile error, not an exception.  Assumed: the evaluation continues, so
// that later independent errors are reported too; nothing can catch it.
namespace goes_on {
  consteval {
    try {
      std::meta::immediate_injection(^^{ int = ; });
    } catch (...) {
      throw "not reached: a parse error is not an exception";
    }
    std::meta::immediate_injection(^^{ constexpr int still_injected = 1; });
  }
  static_assert(still_injected == 1);
}

// Arguments.
consteval {
  std::meta::immediate_injection();
  std::meta::immediate_injection("int v;");
  std::meta::immediate_injection(^^int);
}
// An empty sequence injects nothing.
consteval { std::meta::immediate_injection(^^{ }); }

// Without -ftoken-injection the function is not declared: m3's flag test
// covers the family.
// TODO(diag): "in tokens injected here" note wording and location.

// Expected diagnostics, as the compiler reports them (line numbers are absolute).
// clang: Clang's wording; errors in injected tokens are reported at the
// injection site, with the note there (line 30, not 28, for bad_decl); the
// incomplete declaration of line 37 has no ';' either; the block of the
// argument errors is an error too.
// expected-error@13 {{expected unqualified-id}} expected-note@13 {{in token sequence injected here}}
// expected-error@20 {{use of undeclared identifier 'undeclared'}} expected-note@20 {{in token sequence injected here}}
// expected-error@22 {{redefinition of 'ok'}} expected-note@22 {{in token sequence injected here}}
// expected-note@21 {{previous definition is here}}
// expected-error@30 {{no member named 'missing' in 'built::Half'}} expected-note@30 {{in token sequence injected here}}
// expected-error@37 {{expected expression}} expected-error@37 {{expected ';' after top level declarator}} expected-note@37 {{in token sequence injected here}}
// expected-error@38 {{expected unqualified-id}} expected-note@38 {{in token sequence injected here}}
// expected-error@44 {{expected unqualified-id}} expected-note@44 {{in token sequence injected here}}
// expected-error@45 {{expected member name or ';' after declaration specifiers}} expected-note@45 {{in token sequence injected here}}
// expected-error@48 {{expected expression}} expected-note@48 {{in token sequence injected here}}
// expected-error@58 {{expected unqualified-id}} expected-note@58 {{in token sequence injected here}}
// expected-error@68 {{could not evaluate consteval block}}
// expected-error@69 {{too few arguments to function call}}
// expected-note@*:* {{declared here}}
// expected-error@70 {{no viable conversion from 'const char[7]' to 'token_sequence'}}
// expected-error@71 {{no viable conversion from 'std::meta::info' to 'token_sequence'}}
