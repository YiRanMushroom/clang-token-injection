// recon/spec/behavior.md 2.6, example 1: (consteval { }): the construct is replaced by the tokens it queued.

// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators %s -o %t
// RUN: %t

#include <meta>
using namespace std::meta;
using seq = token_sequence;

int x = 1 + (consteval { queue_injection(^^{ 2 * 3 }); });
// the compiler reads this as:
//   int x = 1 + 2 * 3;

(consteval { queue_injection(^^{ unsigned }); }) long y;      // reads as:  unsigned long y;

static_assert(__is_same(decltype(y), unsigned long));
(consteval { }) int nothing_queued = 5;                       // a block that queues nothing is replaced by nothing
int main() { return x == 7 && nothing_queued == 5 ? 0 : 1; }
