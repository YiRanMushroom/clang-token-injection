// recon/spec/behavior.md 1.2, example 3: values of the type: consteval-only, +, ==, empty, size, subseq, [].

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval seq g1() { return ^^{ a }; }             // OK
consteval seq g2(seq p) { return p + ^^{ z }; }    // OK: + concatenates; values, every copy independent
struct H { static constexpr seq m = ^^{ q }; };    // OK
int main() { auto t = ^^{ a }; }                   // expected-error {{consteval-only value}}
constexpr seq f() { return ^^{ a }; }              // OK: becomes consteval (6a)

static_assert(^^{ a  +  b } == ^^{ a + /*c*/ b }); // OK: equality ignores whitespace, comments, locations
static_assert(^^{ a + b } != ^^{ a + c });         // OK
static_assert(seq{}.empty() && ^^{ }.size() == 0); // OK
static_assert(^^{ a b c }.subseq(1, 1) == ^^{ b });// OK
constexpr auto t = ^^{ a }[5];                     // expected-error {{must be initialized by a constant expression}}

static_assert(g2(g1()) == ^^{ a z } && g1() == ^^{ a });
static_assert(H::m == ^^{ q } && f() == ^^{ a });
