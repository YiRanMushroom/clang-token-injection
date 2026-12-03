// Converted from gcc/testsuite/g++.dg/token-injection/tokenize-no-preprocess-2.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Text made at compile time has no preprocessor directives: a # is a
// token that C++ does not have.
#include <meta>
constexpr auto bad = std::meta::tokenize("#define X 1\n x"); // expected-error {{stray '#' in program}}
// dg2lit: was { dg-excess-errors "stray # in program" }
