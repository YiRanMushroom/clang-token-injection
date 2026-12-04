// Converted from gcc/testsuite/g++.dg/token-injection/class-scope.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Token sequence literals in a class: member function bodies are saved
// as tokens first, and that scan must not balance the parentheses inside
// a literal.

#include <meta>
using std::meta::token_sequence;
using std::meta::info;

struct S {
  static consteval token_sequence open (int n) { return ^^{ f ( ( \(std::meta::reflect_constant(n)) }; }
  static consteval token_sequence close () { return ^^{ ) ] ) }; }
  static consteval token_sequence both () { return ^^{ \(open (1)) \(close ()) }; }
  consteval token_sequence member (token_sequence x) const { return ^^{ [ \(x) }; }
  static consteval token_sequence defarg (token_sequence x = ^^{ ( , }, token_sequence y = ^^{ > }) { return ^^{ \(x) \(y) }; }
  token_sequence nsdmi = ^^{ ) , ; };
  consteval S () {}
};
static_assert (S::defarg () == ^^{ ( , > });
static_assert (S ().nsdmi == ^^{ ) , ; });

static_assert (S::open (1) == ^^{ f ( ( \(std::meta::reflect_constant(1)) });
static_assert (S::close () == ^^{ ) ] ) });
static_assert (S::both () == ^^{ f ( ( \(std::meta::reflect_constant(1)) ) ] ) });
static_assert (S ().member (^^{ ) ; ( }) == ^^{ [ ) ; ( });

struct T {
  consteval {
    __report_tokens (^^{ ( { ) } });	// expected-note-re {{token sequence: ( {{[{]}} ) {{[}]}}}}
  }
};
