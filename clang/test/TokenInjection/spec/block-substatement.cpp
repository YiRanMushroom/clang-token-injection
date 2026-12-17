// Spec 2.1 (GAP-P-READ-BLOCK-SUBSTATEMENT; both modes): a consteval block
// that is a substatement (of if, else, a loop) together with what it injects
// in place is that substatement, as a compound statement; directly in a
// compound statement, what it injects follows it there.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
#include <meta>
using namespace std::meta;
constexpr int plain(int n) {
  int sum = 0;
  for (int i = 0; i < n; ++i) {
    if (i == 1) consteval { queue_injection(^^{ continue; }); }
    else if (i == 3) consteval { queue_injection(^^{ sum += 100; continue; }); }
    sum += i;
  }
  return sum;
}
static_assert(plain(5) == 0 + 2 + 100 + 4);
template <class T> constexpr int tmpl(int n) {
  int sum = 0;
  for (int i = 0; i < n; ++i) {
    if (i == 1) consteval { queue_injection(^^{ continue; }); }
    consteval { queue_injection(^^{ if (i == 4) break; }); }
    sum += i * sizeof(T);
  }
  return sum;
}
static_assert(tmpl<char>(10) == 0 + 2 + 3);
constexpr int loop_body() {
  int k = 0;
  for (int i = 0; i < 3; ++i) consteval { queue_injection(^^{ ++k; ++k; }); }
  return k;
}
static_assert(loop_body() == 6);
