// Converted from gcc/testsuite/g++.dg/token-injection/literal-requires-meta.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify %s
// expected-no-diagnostics
// P4380R1 §2 requires <meta> for any token sequence literal (the GCC test
// expects an error here). This project differs on purpose: the type is
// built in, like std::meta::info (spec 1.2, user ruling 2026-12-09), so the
// literals below compile without the header.

// No #include <meta> on purpose.

constexpr auto t = ^^{ a + b };

consteval void f() {
  auto u = ^^{ };
}
