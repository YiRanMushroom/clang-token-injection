// Numeric literal tokens: equality by type and value, and display_string_of
// as the GCC implementation prints them (T1-NUMLIT). The expected texts are
// GCC's, except where GCC's text would not lex as the same token.
//
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-new-constant-interpreter -triple x86_64-unknown-linux-gnu -fsyntax-only -verify %s
// expected-no-diagnostics

#include <meta>

using namespace std::meta;

consteval bool prints(token_sequence s, const char *text) {
  auto d = display_string_of(s);
  unsigned n = 0;
  while (text[n])
    ++n;
  if (d.size() != n)
    return false;
  for (unsigned i = 0; i != n; ++i)
    if (d[i] != text[i])
      return false;
  return true;
}

// Integers: the value in decimal and the suffix of the literal's type.
static_assert(prints(^^{ 0x10 }, "16"));
static_assert(prints(^^{ 0b101 07 00 0x0 }, "5 7 0 0"));
static_assert(prints(^^{ 1'000 }, "1000"));
static_assert(prints(^^{ 42ULL 42Ul 42LLU 1lu }, "42ull 42ul 42ull 1ul"));
static_assert(prints(^^{ 42uz 42z }, "42ul 42l"));
static_assert(prints(^^{ 1L 1ll 1LL }, "1l 1ll 1ll"));
static_assert(prints(^^{ 100000000000 }, "100000000000l"));
static_assert(prints(^^{ 0x7fffffff 0xffffffff 0x1ffffffff }, "2147483647 4294967295u 8589934591l"));
static_assert(prints(^^{ 18446744073709551615u }, "18446744073709551615ul"));

// Floating: max_digits10 significant digits, trailing zeros dropped.
static_assert(prints(^^{ 0.1 1.50 1e3 }, "1.0000000000000001e-1 1.5e+0 1.0e+3"));
static_assert(prints(^^{ 0x1p4 0x1.8p1 .5 5. 1e+2 0.0 }, "1.6e+1 3.0e+0 5.0e-1 5.0e+0 1.0e+2 0.0"));
static_assert(prints(^^{ 123.456 1e100 2.5e10 }, "1.23456e+2 1.0e+100 2.5e+10"));
static_assert(prints(^^{ 1.0F 1.5L }, "1.0e+0f 1.5e+0l"));

// As GCC since 70a151375c7: user-defined literals keep their spelling,
// extended floating literals print by value with their suffix, character
// literals keep their encoding prefix.
static_assert(prints(^^{ 12_km 0x10_y 1'000_z }, "12_km 0x10_y 1'000_z"));
static_assert(prints(^^{ 1.5_x 1.5f16 1.5bf16 }, "1.5_x 1.5e+0f16 1.5e+0bf16"));
static_assert(prints(^^{ 'a' u8'b' L'c' "s" }, "'a' u8'b' L'c' \"s\""));
static_assert(^^{ 1.5f16 } == ^^{ 1.50f16 } && ^^{ 1.5f16 } != ^^{ 1.5bf16 });

// Constant reflections: the call that makes them, the constant as GCC prints
// it.
static_assert(prints(^^{ \(reflect_constant(1.5)) \(reflect_constant(0.1)) },
                     "std::meta::reflect_constant(1.5e+0) "
                     "std::meta::reflect_constant(1.0000000000000001e-1)"));
static_assert(prints(^^{ \(reflect_constant(1.5f)) \(reflect_constant((_Float16)1.5)) },
                     "std::meta::reflect_constant(1.5e+0f) "
                     "std::meta::reflect_constant(1.5e+0f16)"));
static_assert(prints(^^{ \(reflect_constant(42u)) \(reflect_constant(-3)) \(reflect_constant(true)) },
                     "std::meta::reflect_constant(42) "
                     "std::meta::reflect_constant(-3) "
                     "std::meta::reflect_constant(true)"));
static_assert(prints(^^{ \(reflect_constant('a')) \(reflect_constant(u8'b')) \(reflect_constant(L'c')) },
                     "std::meta::reflect_constant('a') "
                     "std::meta::reflect_constant(u8'b') "
                     "std::meta::reflect_constant(L'c')"));

// Equality by type and value.
static_assert(^^{ 0x10 } == ^^{ 16 });
static_assert(^^{ 1'000 } == ^^{ 1000 });
static_assert(^^{ 1 } != ^^{ 1u });
static_assert(^^{ 1ul } == ^^{ 1lu });
static_assert(^^{ 100000000000 } == ^^{ 100000000000l });
static_assert(^^{ 0xffffffff } == ^^{ 4294967295u });
static_assert(^^{ 2147483648 } != ^^{ 2147483648u });
static_assert(^^{ 42uz } == ^^{ 42ul });
static_assert(^^{ 1.5 } == ^^{ 15e-1 });
static_assert(^^{ 1.5 } != ^^{ 1.5f });
static_assert(^^{ 0x10_y } == ^^{ 16_y });
static_assert(^^{ 12_km } != ^^{ 12_m });
static_assert(tokenize("0x10 1.50") == ^^{ 16 1.5 });
