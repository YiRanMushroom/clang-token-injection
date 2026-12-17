// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s

// recon/spec/behavior.md 1.3: a piece of std::meta::tokenize may be a
// reflection. It becomes one token, the one \(r) inserts; the text pieces
// around it are lexed as before and its token stands between their tokens,
// never joining them.
#include <meta>
using seq = std::meta::token_sequence;
using std::meta::tokenize;

int n = 1;
int f(int x) { return x; }

static_assert(tokenize("f(", ^^n, ") + 1") == ^^{ f(\(^^n)) + 1 });
static_assert(tokenize(^^n) == ^^{ \(^^n) });
static_assert(tokenize(^^n, ^^f) == ^^{ \(^^n) \(^^f) });
static_assert(tokenize("a", ^^n, "b") == ^^{ a \(^^n) b });
static_assert(tokenize("a + ", 3, "ull", ^^n) == ^^{ a + 3ull \(^^n) });
static_assert(tokenize("", ^^n, "") == ^^{ \(^^n) });
static_assert(tokenize(^^n).size() == 1);
static_assert(tokenize("x", ^^n, "y").size() == 3);

// The reflection's token means [: r :] where it is injected.
consteval std::meta::info r() { return ^^n; }
int g() {
  int y = 0;
  consteval { queue_injection(tokenize("y = f(", r(), ") + 1;")); }
  return y;
}

// Without a reflection: unchanged.
static_assert(tokenize("a + ", 3, "ull") == ^^{ a + 3ull });
static_assert(tokenize("f(", 1, ")") == ^^{ f(1) });

// expected-no-diagnostics
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
