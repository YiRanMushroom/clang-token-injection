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

// Anything else: one token that is the value.  It is not a literal token.
static_assert (^^{ \(42) } != ^^{ 42 });
static_assert (^^{ \(42) } == ^^{ \(40 + 2) });
static_assert (^^{ \(42) } != ^^{ \(42u) });
static_assert (^^{ \('c') } != ^^{ 'c' });
static_assert (^^{ \('c') } != ^^{ \(99) });
static_assert (^^{ \(1.5) } == ^^{ \(1.5) });
static_assert (^^{ \(1.5) } != ^^{ 1.5 });
enum E { e0, e1 };
static_assert (^^{ \(e1) } == ^^{ \(e1) });
static_assert (^^{ \(e1) } != ^^{ \(1) });
static_assert (^^{ \(true) } != ^^{ true });	// a value, not the keyword
static_assert (^^{ \(true) } != ^^{ \(1) });

// Except a string, which becomes an ordinary string literal token.
static_assert (^^{ \("a\"b\n") } == ^^{ "a\"b\n" });
static_assert (^^{ \(std::string_view ("hi")) } == ^^{ "hi" });
