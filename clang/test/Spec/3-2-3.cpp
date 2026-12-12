// recon/spec/behavior.md 3.2, example 3: the argument of @std::meta::macro says which call forms the macro has.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

// Added: a receiver r and an argument x, and (below) the definitions of a, b, c.
struct R { };
constexpr R r;
constexpr int x = 1;

namespace decorated {
@std::meta::macro          consteval seq a(seq, seq);   // a!(x) and r.a!(x)
@std::meta::macro(true)    consteval seq b(seq, seq);   // r.b!(x) only
@std::meta::macro(false)   consteval seq c(seq, seq);   // c!(x) only

consteval seq a(seq, seq) { return ^^{ 1 }; }
consteval seq b(seq, seq) { return ^^{ 2 }; }
consteval seq c(seq, seq) { return ^^{ 3 }; }

static_assert(a!(x) == 1);
static_assert(r.a!(x) == 1);
static_assert(r.b!(x) == 2);
int b_plain = b!(x);       // expected-error {{'b!' is declared only for calls with a receiver}}
static_assert(c!(x) == 3);
int c_receiver = r.c!(x);  // expected-error {{'c!' is declared only for calls without a receiver}}
}

// what they declare:
namespace written {
consteval seq a(seq, seq) { return ^^{ 1 }; }
consteval seq b(seq, seq) { return ^^{ 2 }; }
consteval seq c(seq, seq) { return ^^{ 3 }; }

consteval c!(...) = c;
consteval b!(this auto&&, ...) = b;                     // a receiver of any type
// and for a, both
consteval a!(...) = a;
consteval a!(this auto&&, ...) = a;

static_assert(a!(x) == 1);
static_assert(r.a!(x) == 1);
static_assert(r.b!(x) == 2);
int b_plain = b!(x);       // expected-error {{'b!' is declared only for calls with a receiver}}
static_assert(c!(x) == 3);
int c_receiver = r.c!(x);  // expected-error {{'c!' is declared only for calls without a receiver}}
}
