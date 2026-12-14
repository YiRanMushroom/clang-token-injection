// Converted from gcc/testsuite/g++.dg/token-injection/inject-diag-location.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only %s 2>&1 | FileCheck %s --check-prefix=LOC
// P4380R1 §2.11 — errors in injected code point at the token inside the literal; for an identifier built with id(...), at the id call
// clang: errors in injected tokens are reported at the injection site (the
// spelling is an "expanded from here" note); Clang's wording.
// The two cases of §2.11.  TODO(diag): columns are not checked; the note on
// the injecting call is this project's addition (milestone M3 注入位置诊断链).

#include <meta>
#include <gtl/tokens>

// Case 1: a syntax error inside one literal ("VTable auto" in the paper).
struct VTable { int (*f0)(int); };

consteval auto inject_vtable_for() -> void {
  queue_injection(^^{                                   // expected-note@26 {{injected here}} expected-error@26 {{cannot combine with previous 'type-name' declaration specifier}}
    static inline constexpr VTable auto vtable_for = {
      nullptr
    };
  });
}

struct A {
  consteval { inject_vtable_for(); }
};

// Case 2: syntactically fine, but an identifier made by id() is wrong
// ("q" instead of "p"): the error is at the block (spec 0.3a); its "expanded from
// here" note points at the id(...) call that made it.
consteval auto inject_forwarder() -> void {
  auto params = gtl::list_builder(^^{ , });
  auto args = gtl::list_builder(^^{ , });
  for (int k = 0; k < 1; ) {
    params += ^^{ int \(std::meta::id("p", k)) };
    auto pN = std::meta::id("q", k++);  // "expanded from here" (LOC below)
    args += ^^{ \(pN) };
  }
  queue_injection(^^{                                   // expected-note@46 {{injected here}} expected-error@46 {{use of undeclared identifier 'q0'}}
    int forward(\(params)) { return (\(args)); }
  });
}

struct B {
  consteval { inject_forwarder(); }
};
// The identifier made by id() is located at the id(...) call.
// LOC: inject-diag-location.cpp:46:3: error: use of undeclared identifier 'q0'
// LOC: inject-diag-location.cpp:37:15: note: expanded from here

// The same sequence printed first, as §2.11 does to find the cause.
// TODO(api): std::constexpr_print_str is P2758; display_string_of spacing is by
// example only.
consteval auto inject_printed() -> void {
  auto bad = ^^{ int twice(int p0) { return q0 + q0; } };
  std::constexpr_print_str(display_string_of(bad));                 // expected-note {{q0}}
  queue_injection(bad);                                     // expected-note@62 {{injected here}} expected-error@62 2 {{use of undeclared identifier 'q0'}}
}

struct C {
  consteval { inject_printed(); }
};
