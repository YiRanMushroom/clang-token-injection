// Converted from gcc/testsuite/g++.dg/token-injection/phase7-string-concat.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P3294R2 §4.3 — adjacent string literals written in one literal are concatenated (phase 6) before capture;
// string tokens joined later by \tokens are not

#include <meta>

consteval auto cat(std::meta::token_sequence t1, std::meta::token_sequence t2) -> std::meta::token_sequence {
  return ^^{ \tokens(t1) \tokens(t2) };
}

// Unlike the paper, adjacent string literals are still two tokens when
// they are captured: GCC concatenates strings when it parses a
// string-literal, not in the lexer (see IMPLEMENTATION_NOTES.md).
static_assert(^^{ "abc" "def" } != ^^{ "abcdef" });

// This is the two-token sequence "abc" "def", not "abcdef".
static_assert(cat(^^{ "abc" }, ^^{ "def" }) != ^^{ "abcdef" });
static_assert(cat(^^{ "abc" }, ^^{ "def" }) == ^^{ "abc" "def" });
