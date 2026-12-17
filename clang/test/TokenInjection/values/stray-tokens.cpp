// Preprocessing tokens that are no tokens of C++ where the tokens of a
// sequence are lexed (T1-HASH): '#', '##' (also '%:', '%:%:'), a character
// that begins no token, an unterminated literal. As GCC: an error where the
// token is lexed (the literal, the call of tokenize), and the token is
// dropped, so the sequence is still a constant.
//
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-new-constant-interpreter -fsyntax-only -verify %s

#include <meta>
using namespace std::meta;

// Token sequence literals, at any depth.
constexpr auto t1 = ^^{ a # b };          // expected-error {{stray '#' in program}}
constexpr auto t2 = ^^{ a %: b };         // expected-error {{stray '%:' in program}}
constexpr auto t3 = ^^{ a ## b %:%: c };  // expected-error {{stray '##' in program}} expected-error {{stray '%:%:' in program}}
constexpr auto t4 = ^^{ ^^{ # } };        // expected-error {{stray '#' in program}}
constexpr auto t5 = ^^{ a ` b @ c };      // expected-error {{stray '`' in program}}
static_assert(t1 == ^^{ a b });
static_assert(t3 == ^^{ a b c });
static_assert(t5 == ^^{ a b @ c });       // '@' is a token (decorators, spec 13.3)

// An unterminated literal takes the rest of the line (the lexer warns too).
// expected-warning@+2 {{missing terminating ' character}}
// expected-error@+1 {{missing terminating ' character}}
constexpr auto t6 = ^^{ a ' b
};
static_assert(t6 == ^^{ a });

// The interpolators of a nested literal are not stray tokens.
constexpr int x = 1;
constexpr auto t7 = ^^{ ^^{ \(x) $x } };

// tokenize: an error at the call, once per stray token.
constexpr auto k1 = tokenize("#define X 1\n x");  // expected-error {{stray '#' in program}}
constexpr auto k2 = tokenize("a %: b");           // expected-error {{stray '%:' in program}}
constexpr auto k3 = tokenize("a ## b %:%: c");    // expected-error {{stray '##' in program}} expected-error {{stray '%:%:' in program}}
constexpr auto k4 = tokenize("a ", "#", " b");    // expected-error {{stray '#' in program}}
constexpr auto k5 = tokenize("a \\ b @ c");       // expected-error {{stray '\' in program}}
constexpr auto k6 = tokenize("a \x01 b");         // expected-error {{stray '\1' in program}}
constexpr auto k7 = tokenize("x 'y");             // expected-error {{missing terminating ' character}}
constexpr auto k8 = tokenize("x \"y");            // expected-error {{missing terminating " character}}
static_assert(k1 == ^^{ define X 1 x });
static_assert(k3 == ^^{ a b c });
static_assert(k5 == ^^{ a b @ c });
static_assert(k7 == ^^{ x });

// In a function: at the call of tokenize, when the function is evaluated.
consteval bool f() { auto s = tokenize("#"); return s.empty(); }  // expected-error {{stray '#' in program}}
static_assert(f());
consteval bool never_called() { return tokenize("#").empty(); }
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
