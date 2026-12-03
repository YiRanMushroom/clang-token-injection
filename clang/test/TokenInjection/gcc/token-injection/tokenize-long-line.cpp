// Converted from gcc/testsuite/g++.dg/token-injection/tokenize-long-line.C by dg2lit.py
// XFAIL: *
// clang: needs std::meta::queue_injection (T1-INJECT).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// Lexing a long line with tokenize (and native results, which use the
// same code) after the main file has been read crashed in linemap_add:
// the line table is at depth 0 there and a long line starts a new map.

#include <meta>

consteval
{
  std::meta::queue_injection (std::meta::tokenize (
    "constexpr const char *s = \"xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx\"; constexpr int k = 1;"));
}
static_assert (k == 1);
static_assert (s[399] == 'x' && s[400] == 0);
