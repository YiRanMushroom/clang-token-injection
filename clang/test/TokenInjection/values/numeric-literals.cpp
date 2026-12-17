// Numeric literal tokens: equality by type and value; display_string_of
// keeps the spelling of a written literal and prints a constant value as GCC
// does (T1-NUMLIT).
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

// Written literals keep their spelling.
static_assert(prints(^^{ 0x10 }, "0x10"));
static_assert(prints(^^{ 0b101 07 00 0x0 }, "0b101 07 00 0x0"));
static_assert(prints(^^{ 1'000 42ULL 42uz 100000000000 }, "1'000 42ULL 42uz 100000000000"));
static_assert(prints(^^{ 3.5 0.1 1.50 1e3 }, "3.5 0.1 1.50 1e3"));
static_assert(prints(^^{ 0x1p4 0x1.8p1 .5 5. 1e+2 0.0 }, "0x1p4 0x1.8p1 .5 5. 1e+2 0.0"));
static_assert(prints(^^{ 1.0F 1.5L 12_km 1.5_x 1.5f16 1.5bf16 }, "1.0F 1.5L 12_km 1.5_x 1.5f16 1.5bf16"));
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
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fexperimental-new-constant-interpreter -triple x86_64-unknown-linux-gnu -fsyntax-only -verify %s
