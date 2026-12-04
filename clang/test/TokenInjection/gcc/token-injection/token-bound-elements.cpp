// Converted from gcc/testsuite/g++.dg/token-injection/token-bound-elements.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// Compile-time accessors for bound elements (decision of 2026-12-02),
// mirroring token_entity / token_value_text of the native interface:
// is_entity_token, is_value_token, entity_of, constant_of.

#include <meta>

using namespace std::meta;

constexpr int k = 7;
constexpr token_sequence s = ^^{ \(^^int) \(std::meta::reflect_constant(42)) \(std::meta::reflect_constant(2.5)) name \(^^k) };

static_assert (is_entity_token (s[0]) && !is_value_token (s[0]));
static_assert (entity_of (s[0]) == ^^int);
// A constant is interpolated as its reflection: an entity token.
static_assert (is_entity_token (s[1]) && !is_value_token (s[1]));
static_assert (entity_of (s[1]) == std::meta::reflect_constant (42));
static_assert (entity_of (s[2]) == std::meta::reflect_constant (2.5));
static_assert (extract<double> (entity_of (s[2])) == 2.5);
// Value tokens come only from wire_token and the native interface (see
// wire-compile-time.C); none of these is one.
static_assert (!is_entity_token (s[3]) && !is_value_token (s[3]));
static_assert (entity_of (s[4]) == ^^k);

// Any other token throws.
consteval bool
throws_entity (token t)
{
  try { (void) entity_of (t); } catch (const std::meta::exception &) { return true; }
  return false;
}
consteval bool
throws_constant (token t)
{
  try { (void) constant_of (t); } catch (const std::meta::exception &) { return true; }
  return false;
}
static_assert (throws_entity (s[3]) && throws_constant (s[3]));
static_assert (throws_constant (s[0]) && throws_constant (s[1]));
