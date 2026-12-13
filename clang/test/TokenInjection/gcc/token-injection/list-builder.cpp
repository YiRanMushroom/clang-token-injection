// Converted from gcc/testsuite/g++.dg/token-injection/list-builder.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2.1 — gtl::list_builder: delimited concatenation that skips empty pieces and converts to token_sequence
// Behaviour follows the class definition printed in §2.1 and the listing in §4.1.

#include <meta>
#include <gtl/tokens>
#include <string_view>
#include <type_traits>
#include <vector>

using gtl::list_builder;
using std::meta::token_sequence;

// explicit list_builder(token_sequence delim = ^^{ });
static_assert(std::is_constructible_v<list_builder<>, token_sequence>);
static_assert(std::is_default_constructible_v<list_builder<>>);
static_assert(!std::is_convertible_v<token_sequence, list_builder<>>);     // explicit
// operator token_sequence() const — implicit
static_assert(std::is_convertible_v<list_builder<> const&, token_sequence>);

// With a delimiter: placed between pieces, never first or last.
consteval token_sequence comma_list(std::vector<token_sequence> pieces) {
  auto result = gtl::list_builder(^^{ , });
  for (auto const& p : pieces) result += p;
  return result;                                  // implicit conversion
}
static_assert(comma_list({}) == ^^{ });
static_assert(comma_list({^^{ a }}) == ^^{ a });
static_assert(comma_list({^^{ a }, ^^{ b }, ^^{ c }}) == ^^{ a, b, c });
static_assert(comma_list({^^{ int x }, ^^{ char const* y }}) == ^^{ int x, char const* y });

// Empty pieces are skipped: no doubled or leading delimiter.
static_assert(comma_list({^^{ }, ^^{ a }, ^^{ }, ^^{ }, ^^{ b }, ^^{ }}) == ^^{ a, b });
static_assert(comma_list({^^{ }, ^^{ }}) == ^^{ });

// Without a delimiter: plain concatenation (§2.1 `vtable_members`, `forwarders`).
consteval token_sequence statements() {
  auto body = gtl::list_builder();
  body += ^^{ a(); };
  body += ^^{ };
  body += ^^{ b(); };
  return body;
}
static_assert(statements() == ^^{ a(); b(); });

// The delimiter may be several tokens.
consteval token_sequence and_list() {
  list_builder lb(^^{ and also });
  lb += ^^{ x };
  lb += ^^{ y };
  return lb;
}
static_assert(and_list() == ^^{ x and also y });

// operator+=(token)
consteval token_sequence names(int n) {
  auto lb = list_builder(^^{ , });
  for (int k = 0; k < n; ++k) lb += std::meta::id("p", k);
  return lb;
}
static_assert(names(3) == ^^{ p0, p1, p2 });
static_assert(names(0).empty());

// operator+= returns void (§2.1, §4.1).
static_assert(std::is_void_v<decltype(std::declval<list_builder<>&>() += std::declval<token_sequence>())>);
static_assert(std::is_void_v<decltype(std::declval<list_builder<>&>() += std::declval<std::meta::token>())>);

// One builder appended to another: converts, then counts as one piece
// (§2.1 `params += param_tokens(parameters_of(mem));`).
consteval token_sequence nested() {
  auto params = list_builder(^^{ , });
  params += ^^{ void const* };
  params += comma_list({^^{ int }, ^^{ long }});
  params += comma_list({});                       // empty: skipped
  return params;
}
static_assert(nested() == ^^{ void const*, int, long });

// Two declarators on one line, as §2.1 writes them.
consteval bool two_builders() {
  gtl::list_builder params(^^{ , }), args(^^{ , });
  params += ^^{ int p0 };
  args += ^^{ p0 };
  params += ^^{ int p1 };
  args += ^^{ p1 };
  token_sequence p = params, a = args;
  return p == ^^{ int p0, int p1 } && a == ^^{ p0, p1 };
}
static_assert(two_builders());

// A builder is interpolated directly, `\(params)`: it converts to
// token_sequence, so dispatch case 1 applies (more in m2/interp-convertible.C).
consteval token_sequence signature() {
  auto params = list_builder(^^{ , });
  params += ^^{ int a };
  params += ^^{ int b };
  return ^^{ void f(\(params)); };
}
static_assert(signature() == ^^{ void f(int a, int b); });

// The conversion does not consume the builder.
consteval bool reusable() {
  auto lb = list_builder(^^{ | });
  lb += ^^{ a };
  token_sequence first = lb;
  lb += ^^{ b };
  token_sequence second = lb;
  return first == ^^{ a } && second == ^^{ a | b };
}
static_assert(reusable());
