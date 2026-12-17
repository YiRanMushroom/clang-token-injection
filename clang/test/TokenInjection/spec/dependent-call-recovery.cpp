// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s

// Restrictive 3a.5 (by default): a typed macro call whose choice needs a type
// that depends on a template parameter is ill-formed; the call is an
// expression with errors, so a deduced return type is not 'void' after it.
#include <meta>
#include <string>
using seq = std::meta::token_sequence;
consteval seq ser_impl(seq, seq) { return ^^{ std::string("x") }; }
consteval serialize!(int) = ser_impl;
template <class T> std::string f1(T t) { auto g = [](auto u) { return serialize!(u); }; return g(t); } // expected-error {{call to macro 'serialize!' cannot be expanded where the choice of the macro depends on a template parameter}}
std::string f2(int t) { auto g = [](auto u) { return serialize!(u); }; std::string s = g(t); return s; } // expected-error {{call to macro 'serialize!' cannot be expanded where the choice of the macro depends on a template parameter}}
