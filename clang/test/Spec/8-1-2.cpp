// recon/spec/behavior.md 8.1, example 2: the queue of one declaration: a token-sequence decorator
// brought in by then() runs before an info decorator that was still waiting.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;
using seq = token_sequence;

// Test scaffolding: a record of what ran, in order.
struct Log { };
consteval void log(int code) { annotate(^^Log, reflect_constant(code), true); }
consteval int runs() { return annotations_of(^^Log).size(); }
consteval int entry(int i) { return extract<int>(annotations_of(^^Log)[i]); }

// The decorators the example describes: a and b take `info`, a returns then(^^t), t takes a token
// sequence. Each records its run: a 1, t 2, b 3.
consteval decorator_result t(seq decl) { log(2); return keep(); }
consteval decorator_result a(info c) { log(1); return then(^^t); }
consteval decorator_result b(info c) { log(3); return keep(); }

@a @b struct S { };          // a, b take `info`;  a returns then(^^t), and t takes a token sequence
// order:  a,  t (of an earlier kind than b, so it goes first),  b
static_assert(runs() == 3);
static_assert(entry(0) == 1 && entry(1) == 2 && entry(2) == 3);
