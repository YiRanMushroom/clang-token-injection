// Converted from gcc/testsuite/g++.dg/token-injection/native-call-not-source.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fnative-call -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// X4: the argument of native_call is passed as source_text_of: it has to
// be one piece of source text (user decision 2026-12-02).

#include <meta>

using std::meta::native_call;

std::meta::native_result f (const char *);
constexpr auto x = ^^{ x };

// clang: an uncaught std::meta::exception is the error of the constant
// expression (the initializer of the constexpr variable); its message is a
// note.
constexpr auto t1 = native_call (^^f, ^^{ a \(x) }); // expected-error {{must be initialized by a constant expression}} expected-note@*:* {{the token sequence is not one piece of source text}}
constexpr auto t2 = native_call (^^f, ^^{ a } + ^^{ b }); // expected-error {{must be initialized by a constant expression}} expected-note@*:* {{the token sequence is not one piece of source text}}
constexpr auto t3 = native_call (^^f, std::meta::tokenize ("a")); // expected-error {{must be initialized by a constant expression}} expected-note@*:* {{the token sequence is not one piece of source text}}
