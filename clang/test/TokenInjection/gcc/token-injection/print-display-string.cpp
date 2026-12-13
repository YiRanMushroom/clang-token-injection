// Converted from gcc/testsuite/g++.dg/token-injection/print-display-string.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §2.11 — std::constexpr_print_str(display_string_of(e)) prints a token sequence during constant evaluation
// This is the paper's replacement for the P3294R2-era __report_tokens (which
// M1 keeps as an internal builtin: m1/report-tokens.C).

#include <meta>
#include <gtl/tokens>
#include <string_view>

// std::constexpr_print_str (P2758R5) is not in the GCC baseline; this branch
// adds it to <meta>.
// TODO(diag): §2.11 shows clang's form, `note: constexpr message: <text>` at
// the call.  The patterns below only look for the token spellings in order,
// because the spacing of display_string_of is not specified (m2/display_string_of.C).

constexpr auto t1 = ^^{ c = };
constexpr auto t2 = ^^{ a + b; };

consteval {
  std::constexpr_print_str(display_string_of(^^{ \(t1) \(t2) }));   // expected-note-re {{c{{[[:space:]]*}}={{[[:space:]]*}}a{{[[:space:]]*}}+{{[[:space:]]*}}b{{[[:space:]]*}};}}
}

consteval {
  std::constexpr_print_str(display_string_of(t1 + t2));             // expected-note-re {{c{{[[:space:]]*}}={{[[:space:]]*}}a{{[[:space:]]*}}+{{[[:space:]]*}}b{{[[:space:]]*}};}}
}

// Identifiers built with id() and string literals built with str_lit() print
// as their spelling.
consteval {
  auto name = std::meta::id("get_", 1);
  std::constexpr_print_str(display_string_of(^^{ int \(name) = 0; }));     // expected-note {{get_1}}
}

consteval {
  std::constexpr_print_str(display_string_of(std::meta::str_lit("x=", 1)));   // expected-note {{"x=1"}}
}

// A single token.
consteval {
  std::constexpr_print_str(display_string_of((^^{ popcount ( })[0]));     // expected-note {{popcount}}
}

// The §2.11 shape: print a piece while building a larger sequence.
consteval std::meta::token_sequence build(std::string_view prefix) {
  auto inits = gtl::list_builder(^^{ , });
  for (int k = 0; k < 2; ++k) {
    auto pN = std::meta::id(prefix, k);
    auto next_fn = ^^{ static_cast<decltype(\(pN))&&>(\(pN)) };
    std::constexpr_print_str(display_string_of(next_fn));   // expected-note-re {{q0{{.*}}q0}}
    inits += next_fn;                               // expected-note-re@-1 {{q1{{.*}}q1}}
  }
  return inits;
}
consteval { (void) build("q"); }

// The empty sequence prints an empty message.
consteval {
  std::constexpr_print_str(display_string_of(^^{ }));   // expected-note {{}}
}
