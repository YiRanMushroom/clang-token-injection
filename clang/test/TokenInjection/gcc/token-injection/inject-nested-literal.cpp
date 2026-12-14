// Converted from gcc/testsuite/g++.dg/token-injection/inject-nested-literal.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §3.10 — a token sequence literal inside injected tokens: its interpolators (\(e), \id, \tokens, packs) belong to it and are parsed when the injected tokens are

#include <meta>
#include <string_view>

constexpr int $k = 100;

// The inner literal has interpolators and a name with '$'.
consteval {
  queue_injection(^^{
    consteval std::meta::token_sequence make(int n) {
      return ^^{ constexpr int nested = \(std::meta::reflect_constant(n)) + \(std::meta::reflect_constant(n)) + \(std::meta::reflect_constant(n)) + $k; };
    }
    consteval { queue_injection(make(7)); }
  });
}
static_assert(nested == 121);

// The outer literal copied the interpolators as raw tokens.
constexpr auto outer = ^^{ ^^{ \(a) \(b) \(c) } };
static_assert(outer.size() == 15);
static_assert(token_kind_of(outer[2]) == std::meta::token_kind::unknown);

// Interpolators of the outer literal next to those of the inner one.  The
// inner ones are evaluated where the injected tokens are parsed, so they see
// nm and factor, not name and v.
consteval std::meta::token_sequence gen(std::string_view name, int v) {
  return ^^{
    consteval std::meta::token_sequence \(std::meta::id("make_", name))(int n) {
      auto nm = std::meta::id(\(std::meta::str_lit(name)));
      int factor = \(std::meta::reflect_constant(v));
      return ^^{ constexpr int \(nm) = \(std::meta::reflect_constant(n)) * \(std::meta::reflect_constant(factor)); };
    }
    consteval { queue_injection(\(std::meta::id("make_", name))(3)); }
  };
}
consteval { queue_injection(gen("alpha", 5)); }
consteval { queue_injection(gen("beta", 7)); }
static_assert(alpha == 15 && beta == 21);

// \id, \tokens and packs in the inner literal; two interpolators in a row.
consteval {
  queue_injection(^^{
    template <class... Ts>
    consteval std::meta::token_sequence pack_sum(Ts... vs) {
      auto plus = ^^{ + };
      return ^^{ constexpr int \(std::meta::id("sum", sizeof...(vs))) = (\(std::meta::reflect_constant(vs)...; plus)) + f(\(std::meta::reflect_constant(vs)...)) \(plus) 1; };
    }
    consteval std::meta::token_sequence two_parts() {
      auto a = ^^{ constexpr int }, b = ^^{ parts };
      return ^^{ \(a)\(b) = 9; };
    }
    constexpr int f(int a, int b, int c) { return a * b * c; }
    consteval {
      queue_injection(pack_sum(1, 2, 3));
      queue_injection(two_parts());
    }
  });
}
static_assert(sum3 == 13 && parts == 9);

// Three levels, the innermost parsed two injections later.
consteval {
  queue_injection(^^{
    consteval std::meta::token_sequence level1(int x) {
      return ^^{
	consteval std::meta::token_sequence level2(int y) {
	  return ^^{ constexpr int deep = \(std::meta::reflect_constant(y)) + 1; };
	}
	consteval { queue_injection(level2(\(std::meta::reflect_constant(x)) * 2)); }
      };
    }
    consteval { queue_injection(level1(10)); }
  });
}
static_assert(deep == 21);

// A member function body is parsed late, from the injected tokens.
consteval {
  queue_injection(^^{
    struct Gen {
      static consteval std::meta::token_sequence member(int n) {
	auto name = ^^{ m };
	std::meta::token_sequence r;
	r = ^^{ int \(name) = \(std::meta::reflect_constant(n)); };
	return r;
      }
    };
  });
}
struct S {
  consteval { queue_injection(Gen::member(4)); }
};
static_assert(S{}.m == 4);

// In a block the literal is first met in a tentative parse.
constexpr int block() {
  consteval {
    queue_injection(^^{
      int r = 0;
      consteval {
	auto a = ^^{ r += }, b = ^^{ 5; };
	std::meta::token_sequence t;
	t = ^^{ \(a)\(b) };
	queue_injection(t);
	queue_injection(^^{ \(a)\(b) });
      }
      return r;
    });
  }
}
static_assert(block() == 10);

// The inner literal is checked only when it is parsed (never, here).
constexpr auto unchecked = ^^{ auto bad = ^^{ \(no_such_name) \(nor_this) }; };

// clang: Clang's wording.
consteval {
  queue_injection(^^{ constexpr auto bad = ^^{ \(no_such_name) }; });	// expected-error@121 {{use of undeclared identifier 'no_such_name'}}
  // expected-note@121 {{in token sequence injected here}}
}
