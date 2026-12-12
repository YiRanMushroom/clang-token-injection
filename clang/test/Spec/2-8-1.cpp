// recon/spec/behavior.md 2.8, example 1: try_queue_injection is declared in <meta>.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// expected-no-diagnostics
#include <vector>
#include <meta>
using namespace std::meta;
using seq = token_sequence;

// namespace std::meta {
//   consteval std::vector<bool> try_queue_injection(std::vector<token_sequence> items);    // from <meta>
// }
consteval {
  std::vector<token_sequence> items = { ^^{ int t1 = 1; } };
  std::vector<bool> r = std::meta::try_queue_injection(items);
  if (r.size() != 1 || !r[0]) throw 1;
}
int *use_t1 = &t1;
