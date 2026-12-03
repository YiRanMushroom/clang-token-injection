// Converted from gcc/testsuite/g++.dg/token-injection/inject-postfix-increment-context.C by dg2lit.py
// XFAIL: *
// clang: needs entity tokens that designate their entity where injected tokens are parsed (T1-ENTITY).
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// P4380R1 §4.1 — postfix increment; the target class is obtained from the injection context (example from P3294R2 §4.7)

#include <meta>

// P4380R1 gives no way for a plain consteval block to ask for its injection
// context (hooks get the entity as an argument, macros have
// macro_expansion_context()).
// TODO(api): the closest C++26 spelling is believed to be
// access_context::current().scope() evaluated as a default argument (so that it
// is evaluated in the caller's consteval block, whose scope is the class).
// Verify against GCC's <meta> that the scope of a class-scope consteval block
// is reported as the class.
consteval auto postfix_increment(
    std::meta::info T = std::meta::access_context::current().scope()) -> void {
  queue_injection(^^{
    auto operator++(int) -> \(T) {
      auto tmp = *this;
      ++*this;
      return tmp;
    }
  });
}

struct C {
  int i;
  auto operator++() -> C& { ++i; return *this; }
  consteval { postfix_increment(); }
};

int main() {
  C c{1};
  C old = c++;
  if (old.i != 1 || c.i != 2) __builtin_abort();
}
