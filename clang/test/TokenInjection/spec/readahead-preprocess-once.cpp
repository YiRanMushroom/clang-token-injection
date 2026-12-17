// recon/spec/behavior.md 0.1 and 2.9 (review [3.5], user 2026-12-14): tokens
// are preprocessed once, when they are first needed, by the parser or by a
// read-ahead. A __COUNTER__ that a read-ahead reaches takes its value then,
// and a directive acts when the read-ahead first reaches it, also in tokens
// queue_resume_at then removes; the parser does not preprocess them again.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <meta>
using namespace std::meta;

constexpr int c0 = __COUNTER__;

// Read ahead over a group, then remove it.
consteval {
  info here = current_input();
  info end = skip_group(here);
  if (tokens_between(here, end) != ^^{ (1) })
    throw 1;
  queue_resume_at(end);
}
(
__COUNTER__
#define READ_AHEAD 7
#pragma message("read ahead once") // expected-warning {{read ahead once}}
)
constexpr int c2 = __COUNTER__;
static_assert(c0 == 0 && c2 == 2);
static_assert(READ_AHEAD == 7);

// Read ahead over tokens the parser then reads: their __COUNTER__ keeps the
// value it took when read ahead, and the directive does not act again.
consteval {
  info p = current_input();
  while (!token_at(p).is("("))
    p = next_input(p);
  if (!(token_at(next_input(p)) == ^^{ 3 }[0]))
    throw 2;
}
constexpr int c3 = (__COUNTER__
#pragma message("read by both") // expected-warning {{read by both}}
);
constexpr int c4 = __COUNTER__;
static_assert(c3 == 3 && c4 == 4);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support \
// RUN:   -fsyntax-only -Xclang -verify %s
