// recon/spec/behavior.md 3.1, example 1: a macro declaration: a name, a parameter list and an implementation.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

consteval seq twice_impl(seq receiver, seq args) {
  return ^^{ (\(args)) * 2 };
}

consteval twice!(...) = twice_impl;      // no return type, no body
