// Converted from gcc/testsuite/g++.dg/token-injection/interp-id-first-arg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P3294R2 §4.2 — the first argument of \id must be string-like; \id needs at least one argument

#include <meta>
#include <string_view>
using namespace std::literals;

constexpr auto t1 = ^^{ \(std::meta::id(1, "x"sv)) };     // expected-error {{}}
constexpr auto t2 = ^^{ \(std::meta::id(1)) };            // expected-error {{}}
constexpr auto t3 = ^^{ \(std::meta::id()) };             // expected-error {{}}
constexpr auto t4 = ^^{ \(std::meta::id("x"sv, 1.5)) };   // expected-error {{}}
constexpr auto t5 = ^^{ \(std::meta::id("x"sv, ^^int)) }; // expected-error {{}}
