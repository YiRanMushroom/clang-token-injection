// recon/spec/behavior.md 2.9, example 2: a macro reads the tokens after its call: peek!, and a macro that takes the block after it.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// expected-no-diagnostics
#include <string_view>
#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval void error(const char *msg) { throw msg; }
struct fake_mutex { constexpr void lock() { ++locks; } int locks = 0; };
namespace std { template <class M> struct lock_guard { constexpr lock_guard(M &m) { m.lock(); } }; }

consteval seq peek_impl(seq, seq) {
  auto t = std::meta::token_at(std::meta::current_input());
  return t.is_empty() ? ^^{ "end" } : ^^{ "more" };
}
consteval peek!(...) = peek_impl;

struct S { const char *a = peek!(); };    // "more": the next token is `;`

// A macro that takes the block after its call:
consteval seq locked_impl(seq, seq mtx) {
  auto p = std::meta::current_input();
  if (!std::meta::token_at(p).is("{")) error("locked!: a block must follow");
  auto end = std::meta::skip_group(p);
  seq body = std::meta::tokens_between(p, end);      // `{ ... }`, the braces included
  std::meta::queue_resume_at(end);                   // the block is not read again after the expansion
  return ^^{ { std::lock_guard _g(\(mtx)); \(body) } };
}
consteval locked!(...) = locked_impl;

static_assert(std::string_view(S{}.a) == "more");
constexpr const char *at_end[] = { peek!() };        // the closing bracket around the call is the end
static_assert(std::string_view(at_end[0]) == "end");
constexpr int use_locked() {
  fake_mutex m;
  int n = 0;
  locked!(m) { ++n; }
  return m.locks * 10 + n;                           // locked once, and the block ran once
}
static_assert(use_locked() == 11);
