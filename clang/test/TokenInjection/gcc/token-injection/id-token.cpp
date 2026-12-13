// Converted from gcc/testsuite/g++.dg/token-injection/id-token.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2.1 — std::meta::id(Ts const&...) returns one std::meta::token whose kind is identifier
// (construction, interpolation and equality of id() results are M1:
// m1/id-basic.C; this file checks what needs `token` as a type)

#include <meta>
#include <gtl/tokens>
#include <string>
#include <string_view>
#include <type_traits>

using std::meta::id;       // as the paper does in §2.1
using std::meta::token;
using std::meta::token_sequence;

// template <class... Ts> consteval auto id(Ts const&...) -> token;
static_assert(std::is_same_v<decltype(id("p", 0)), token>);
static_assert(std::is_same_v<decltype(std::meta::id(std::string_view("x"))), token>);

// "So std::meta::id("p", 0) is the token p0."
static_assert(id("p", 0) == ^^{ p0 });
static_assert(token_kind_of(id("p", 0)) == std::meta::token_kind::identifier);
static_assert(identifier_of(id("p", 0)) == "p0");

// "an arbitrary sequence of integers or strings"
static_assert(identifier_of(id("a")) == "a");
static_assert(identifier_of(id("a", 1, "b", 2)) == "a1b2");
static_assert(identifier_of(id("_", 10u)) == "_10");
static_assert(identifier_of(id("v", 123456789012ll)) == "v123456789012");
static_assert(identifier_of(id(std::string_view("get_"), std::string_view("x"))) == "get_x");
consteval bool from_std_string() {
  std::string s = "dyn";
  return identifier_of(id(s, "_", 1)) == "dyn_1";
}
static_assert(from_std_string());

// identifier_of(info) results go straight in (§2.1 `id(identifier_of(mem))`,
// §2.8 `id(name, "_")`).
struct S { int field; void draw(); };
static_assert(id(identifier_of(^^S::draw)) == ^^{ draw });
static_assert(id(identifier_of(^^S::field), "_") == ^^{ field_ });

// One token, however many arguments; usable wherever a token is.
static_assert((^^{ \(id("a", 1, "b")) }).size() == 1);
static_assert(token_sequence{id("x"), id("y")} == ^^{ x y });
static_assert(^^{ auto } + id("v", 0) == ^^{ auto v0 });

consteval token_sequence params(int n) {
  auto out = gtl::list_builder(^^{ , });
  for (int k = 0; k < n; ++k) {
    auto pN = id("p", k);                        // named first, then \(pN): §2.1
    out += ^^{ auto&& \(pN) };
  }
  return out;
}
static_assert(params(2) == ^^{ auto&& p0, auto&& p1 });

// DECIDED (see IMPLEMENTATION_NOTES.md): id() spelling a keyword — the paper says the result "is an
// identifier (its token_kind is identifier)" without excluding keyword
// spellings.  Implemented: id("int") is rejected like any other spelling
// that is not an identifier (m1/id-invalid.C), so the kind never lies.
template <auto F>
constexpr bool is_constant = requires { typename std::integral_constant<int, (F(), 0)>; };
static_assert(is_constant<[] { return id("integer") == ^^{ integer }; }>);
static_assert(!is_constant<[] { return id("int") == ^^{ int }; }>);
static_assert(!is_constant<[] { return id("re", "turn") == ^^{ return }; }>);
