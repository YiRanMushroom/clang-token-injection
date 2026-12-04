// Converted from gcc/testsuite/g++.dg/decorators/neg-flag-off.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// X2 decorators — @ is only a token with -fmetaclass; without it, it is the stray character it always was

#include <meta>

consteval auto keep(std::meta::info p) -> std::meta::token_sequence { return ^^{ int v; }; }

// clang: Clang's wording for the stray '@'.
@keep struct S { };              // expected-error {{expected unqualified-id}}
