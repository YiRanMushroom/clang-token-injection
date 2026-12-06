// Converted from gcc/testsuite/g++.dg/token-injection/macro-raw-template-id.C by dg2lit.py
// REQUIRES: cxx-stdlib
// clang: -Wno-parentheses: a chained comparison a < b > c is an error by
// default in C++26 (GCC warns).
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -Wno-parentheses -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// name<template-args>!(...) of a raw-token macro template: the function
// template is found by ordinary lookup, the template arguments are given
// explicitly (no deduction for macros), then the macro is called like any
// raw-token macro; also at namespace scope, as a declaration.

#include <meta>

using seq = std::meta::token_sequence;

namespace lib
{
  // The macro gets the type as a constant (^^T) before making tokens.
  template <class T>
  consteval seq
  declare_size (seq, seq args)
  {
    if (!std::meta::is_class_type (^^T))
      throw std::meta::exception ("not a class", ^^T);
    return ^^{ constexpr std::size_t \(args) = sizeof (\(^^T)); };
  } template <class T> consteval declare_size!(...) = declare_size<T>; template <class T> consteval declare_size!(this auto&&, ...) = declare_size<T>;

  template <int N>
  consteval seq
  times (seq, seq args)
  { return ^^{ (\(args)) * \(std::meta::reflect_constant (N)) }; } template <int N> consteval times!(...) = times<N>;

  template <class T, class U>
  consteval seq
  two (seq, seq)
  { return ^^{ 0 }; } template <class T, class U> consteval two!(...) = two<T, U>;

  template <class T, class U = int>
  consteval seq
  defaulted (seq, seq)
  { return ^^{ sizeof (\(^^T)) + sizeof (\(^^U)) }; } template <class T, class U = int> consteval defaulted!(...) = defaulted<T, U>;
}

struct point { int x, y; };

// At namespace scope, as a declaration.
lib::declare_size<point>!(point_size);
static_assert (point_size == 2 * sizeof (int));

// In an expression; a defaulted template parameter may be left out.
static_assert (lib::times<3>!(14) == 42);
static_assert (lib::defaulted<char>!() == 1 + sizeof (int));

void
f ()
{
  lib::declare_size<point>!(local_size);
  static_assert (local_size == point_size);
}

// Not a macro: a < b > !(c) is still a comparison.
constexpr int a = 1, b = 2, c = 0;
static_assert ((a < b > !(c)) == false);
constexpr bool g = a < b > !c;
static_assert (!g);

// Errors.
// clang: Clang's wording; the reasons (template argument mismatch, the
// uncaught exception) are notes.
lib::declare_size<42>!(bad1);          // expected-error {{no macro 'declare_size!' accepts the arguments}}
lib::declare_size<int>!(bad2);         // expected-error {{expansion of macro 'declare_size!' is not a constant expression}}
int bad3 = lib::two<int>!();           // expected-error {{no macro 'two!' accepts the arguments}}
// dg2lit: was { dg-prune-output "uncaught exception" }
