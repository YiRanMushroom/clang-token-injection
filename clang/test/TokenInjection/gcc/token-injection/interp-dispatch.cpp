// Converted from gcc/testsuite/g++.dg/token-injection/interp-dispatch.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1: \(e) is dispatched on the type and value of e.

#include <meta>
#include <string_view>
using std::meta::token_sequence;
using std::meta::info;

constexpr token_sequence seq = ^^{ a , b };
constexpr token_sequence none = ^^{ };

// A token sequence: its tokens, in place.
static_assert (^^{ f ( \(seq) ) } == ^^{ f ( a , b ) });
static_assert (^^{ \(none) x \(none) } == ^^{ x });
static_assert (^^{ \(seq) \(seq) } != ^^{ a , ba , b });
static_assert (^^{ \(^^{ \(^^{ deep }) }) } == ^^{ deep });

// Any other reflection: one token.
static_assert (^^{ \(^^int) } != ^^{ int });
static_assert (^^{ \(^^int) } == ^^{ \(^^int) });
static_assert (^^{ \(^^int) } != ^^{ \(^^long) });
static_assert (^^{ \(^^::) } != none);
static_assert (^^{ \(^^::) }.size () == 1);
static_assert (^^{ \(info{}) } != none);

// Anything else is an error (interp-value-bad-type.C); a value is
// inserted as the reflection of a constant, one entity token.
using std::meta::reflect_constant;
static_assert (^^{ \(reflect_constant (42)) } != ^^{ 42 });
static_assert (^^{ \(reflect_constant (42)) } == ^^{ \(reflect_constant (40 + 2)) });
static_assert (^^{ \(reflect_constant (42)) } != ^^{ \(reflect_constant (42u)) });
static_assert (^^{ \(reflect_constant ('c')) } != ^^{ \(reflect_constant (99)) });
enum E { e0, e1 };
static_assert (^^{ \(reflect_constant (e1)) } == ^^{ \(reflect_constant (e1)) });
static_assert (^^{ \(reflect_constant (e1)) } != ^^{ \(reflect_constant (1)) });
static_assert (^^{ \(reflect_constant (true)) } != ^^{ true });

// A string literal token is made with str_lit.
static_assert (^^{ \(std::meta::str_lit ("a\"b\n")) } == ^^{ "a\"b\n" });
static_assert (^^{ \(std::meta::str_lit (std::string_view ("hi"))) } == ^^{ "hi" });
