// Converted from gcc/testsuite/g++.dg/token-injection/interp-id-invalid.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P3294R2 §4.2 — \id must produce something that is a valid identifier
// (the paper never says what happens otherwise; this project diagnoses it when
// the token sequence expression is evaluated)

#include <meta>
#include <string_view>
using namespace std::literals;

constexpr auto t1 = ^^{ \(std::meta::id(""sv)) };        // expected-error {{}}
constexpr auto t2 = ^^{ \(std::meta::id("a b"sv)) };     // expected-error {{}}
constexpr auto t3 = ^^{ \(std::meta::id("1x"sv)) };      // expected-error {{}}
constexpr auto t4 = ^^{ \(std::meta::id("a+b"sv)) };     // expected-error {{}}
constexpr auto t5 = ^^{ \(std::meta::id("x"sv, -1)) };   // expected-error {{}}

// Not tested here (see INDEX.md, ambiguities): \(std::meta::id("int"sv)), \(std::meta::id("__x"sv)).
