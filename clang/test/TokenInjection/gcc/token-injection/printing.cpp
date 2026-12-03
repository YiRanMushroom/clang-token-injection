// Converted from gcc/testsuite/g++.dg/token-injection/printing.C by dg2lit.py
// XFAIL: *
// clang: numeric literals print by their spelling (0x10), GCC prints their value (16) (T1-NUMLIT).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// How a token sequence is printed.

#include <meta>
#include <string_view>
using namespace std::meta;


consteval {
  __report_tokens (^^{ struct S { int x = 0x10; }; });	// expected-note {{token sequence: struct S { int x = 16; };}}
  __report_tokens (^^{ "s" u8"t" L"w" 'c' 12_km "x"_s });	// expected-note {{token sequence: "s" u8"t" L"w" 'c' 12_km "x"_s}}
  __report_tokens (^^{ <=> ... -> :: [: :] ^^ and });	// expected-note {{token sequence: <=> ... -> :: [: :] ^^ and}}
  __report_tokens (^^{ \(^^int) \(^^::) \(true) \(42) \("q") });	// expected-note {{token sequence: ^^int ^^:: true 42 "q"}}
}

static_assert (^^{ a } == ^^{ b });	// expected-error {{static assertion failed}}
