// Converted from gcc/testsuite/g++.dg/token-injection/inject-token-kinds.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2 — every kind of token the M2 library makes, through an injection: value tokens keep type and value, string values are literals, operators and punctuators are themselves, tokenize output parses like source, a local constexpr sequence can be interpolated in a consteval block

#include <meta>
#include <gtl/tokens>
#include <string_view>

using namespace std::literals;

enum class E { a, b = 5 };

// Value tokens: the constant with its type, not a literal of that spelling.
consteval {
  queue_injection(^^{
    constexpr auto v_int = \(std::meta::reflect_constant(42));
    constexpr auto v_neg = \(std::meta::reflect_constant(-7));
    constexpr auto v_ull = \(std::meta::reflect_constant(5ull));
    constexpr auto v_short = \(std::meta::reflect_constant(short(3)));
    constexpr auto v_char = \(std::meta::reflect_constant('x'));
    constexpr auto v_bool = \(std::meta::reflect_constant(true));
    constexpr auto v_dbl = \(std::meta::reflect_constant(1.5));
    constexpr auto v_enum = \(std::meta::reflect_constant(E::b));
    constexpr int arr[\(std::meta::reflect_constant(3))] = { \(std::meta::reflect_constant(1)), \(std::meta::reflect_constant(2)), \(std::meta::reflect_constant(3)) };
    constexpr int after_minus = 10 - \(std::meta::reflect_constant(-7));
  });
}
static_assert(v_int == 42 && ^^decltype(v_int) == ^^const int);
static_assert(v_neg == -7);
static_assert(v_ull == 5 && ^^decltype(v_ull) == ^^const unsigned long long);
static_assert(v_short == 3 && ^^decltype(v_short) == ^^const short);
static_assert(v_char == 'x' && ^^decltype(v_char) == ^^const char);
static_assert(v_bool && ^^decltype(v_bool) == ^^const bool);
static_assert(v_dbl == 1.5 && ^^decltype(v_dbl) == ^^const double);
static_assert(v_enum == E::b && ^^decltype(v_enum) == ^^const E);
static_assert(sizeof(arr) == 3 * sizeof(int) && arr[2] == 3);
static_assert(after_minus == 17);

// A value token in a template argument, a case label and a bit-field width.
template <int N> struct W { static constexpr int value = N; };
struct Bits {
  consteval {
    queue_injection(^^{
      unsigned field : \(std::meta::reflect_constant(3));
      static constexpr int w = W<(\(std::meta::reflect_constant(11)))>::value;
      static constexpr int pick(int i) {
	switch (i) { case \(std::meta::reflect_constant(1)): return 10; default: return 20; }
      }
    });
  }
};
static_assert(Bits::w == 11 && Bits::pick(1) == 10 && Bits::pick(2) == 20);

// Strings, operators, punctuators, identifiers.
consteval {
  using std::meta::punctuator;
  auto name = std::meta::id("made_", 1);
  queue_injection(^^{
    constexpr std::string_view \(name) = \(std::meta::str_lit("a\"b"sv));
    constexpr int op = 6 \(std::meta::operators::op_star) 7;
    constexpr int $dollar = (1 \(punctuator::comma) 2);
  });
}
static_assert(made_1 == "a\"b"sv && op == 42 && $dollar == 2);

// tokenize: ordinary tokens, suffixes included.
consteval {
  queue_injection(std::meta::tokenize("constexpr auto tk = ", 12, "ull + 0x10;"));
}
static_assert(tk == 28 && ^^decltype(tk) == ^^const unsigned long long);

// A sequence built with the library and taken apart again.
consteval {
  gtl::list_builder lb(^^{ + });
  for (int i = 1; i <= 4; ++i)
    lb += ^^{ \(std::meta::reflect_constant(i)) };
  std::meta::token_sequence sum = lb;
  auto decl = ^^{ constexpr int total = } + sum + ^^{ ; };
  queue_injection(decl.subseq(0, decl.size() - 1) + decl.back());
  // A token is not a token_sequence (the paper has no such overload).
  queue_injection(std::meta::token_sequence{ ^^{ ; }[0] });
}
static_assert(total == 10);

// Interpolating a constexpr local of the enclosing function from a consteval
// block is not an odr-use.
constexpr int local() {
  constexpr auto piece = ^^{ 40 };
  constexpr int two = 2;
  consteval {
    queue_injection(^^{ return \(piece) + \(std::meta::reflect_constant(two)); });
  }
}
static_assert(local() == 42);
