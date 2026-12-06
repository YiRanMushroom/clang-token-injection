// Converted from gcc/testsuite/g++.dg/token-injection/tokenize-no-preprocess.C by dg2lit.py
//
// Preprocessing happens before everything else; text made at compile
// time (std::meta::tokenize, the result of a native function) is lexed
// only: no preprocessor macro is expanded and there are no directives
// (user decision 2026-12-02).  Our own macro calls in such text are
// expanded when the result is parsed.
#include <meta>
using seq = std::meta::token_sequence;
#define MAX 100
#define LIMIT 1
consteval seq mk(seq, seq) { return std::meta::tokenize("LIMIT"); } consteval mk!(...) = mk;
constexpr int first = LIMIT;
#undef LIMIT
#define LIMIT 2
constexpr int second = LIMIT;
#undef LIMIT
#undef MAX
constexpr int LIMIT = 7, MAX = 40;
static_assert(first == 1 and second == 2);
// The identifier LIMIT, looked up as an ordinary name; not 1, 2 or 3.
static_assert(mk!() == 7);
consteval seq mx(seq, seq) { return std::meta::tokenize("MAX + 1"); } consteval mx!(...) = mx;
static_assert(mx!() == 41);
#define MAX 100
#define LIMIT 3
static_assert(std::meta::tokenize("MAX + LIMIT").size() == 3);
static_assert(std::meta::tokenize("MAX")[0] == std::meta::id("MAX"));
static_assert(std::meta::tokenize("__LINE__")[0] == std::meta::id("__LINE__"));
#undef MAX
#undef LIMIT

// Our own macros: outer first, the result is scanned again where it is
// spliced.
consteval seq inner(seq, seq a) { return ^^{ (\(a) + 1) }; } consteval inner!(...) = inner;
consteval seq outer(seq, seq) { return std::meta::tokenize("inner!(41)"); } consteval outer!(...) = outer;
static_assert(outer!() == 42);

// Lines and comments.
consteval seq lines(seq, seq) { return std::meta::tokenize("1 +\n 2 // c\n + 3 /* d */\n"); } consteval lines!(...) = lines;
static_assert(lines!() == 6);
static_assert(std::meta::tokenize("a\nb").size() == 2);

// RUN lines at the end: the test depends on its line numbers
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
