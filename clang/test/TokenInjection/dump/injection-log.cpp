// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fproc-macro -fexperimental-new-constant-interpreter -fsyntax-only -fdump-lang-injection=stdout %s | FileCheck %s --match-full-lines --strict-whitespace
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fproc-macro -fexperimental-new-constant-interpreter -fsyntax-only -fdump-lang-injection=%t.log %s
// RUN: FileCheck %s --match-full-lines --strict-whitespace < %t.log
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fproc-macro -fexperimental-new-constant-interpreter -fsyntax-only %s | count 0

// The expansion log (-fdump-lang-injection, T4-DUMP-LOG), in the format of
// the GCC implementation: one record per event in the order of the events,
// the tokens formatted as pretty_string_of; an event while injected tokens
// are parsed, or while a macro is evaluated, is one level deeper.

#include <meta>

using seq = std::meta::token_sequence;
using std::meta::info;

// CHECK:;; -fdump-lang-injection, format 1

namespace ns {
consteval seq make_getter(seq, seq args) {
  return ^^{ int get() const { if (true) { return \(args); } return 0; } };
}
} // namespace ns

struct S {
  int x;
  ns::make_getter!(x)
};
// CHECK-NEXT:#1 macro:raw ns::make_getter at {{.*}}injection-log.cpp:26:7
// CHECK-NEXT:  | int get() const {
// CHECK-NEXT:  |   if (true) {
// CHECK-NEXT:  |     return x;
// CHECK-NEXT:  |   }
// CHECK-NEXT:  |   return 0;
// CHECK-NEXT:  | }

struct P { int v; };
consteval seq dbl(seq r, seq) { return ^^{ ((\(r)).v * 2) }; }
consteval seq twice(seq, seq args) { return ^^{ (\(args)) * 2 }; }
// An expansion that is another macro call: nested.
consteval seq answer(seq, seq) { return ^^{ twice!(21) }; }
// Entity and value tokens are marked.
consteval seq typed(seq, seq) { return ^^{ \(^^P) q = {\(42)}; }; }

int use() {
  P p{4};
  int a = p.dbl!();
  int d = answer!();
  typed!();
  return a + d + q.v;
}
// CHECK-NEXT:#2 macro:receiver dbl at {{.*}}:46:13
// CHECK-NEXT:  | ((p).v * 2)
// CHECK-NEXT:#3 macro:raw answer at {{.*}}:47:11
// CHECK-NEXT:  | twice!(21)
// CHECK-NEXT:  #4 macro:raw twice at {{.*}}:40:45
// CHECK-NEXT:    | (21) * 2
// CHECK-NEXT:#5 macro:raw typed at {{.*}}:48:3
// CHECK-NEXT:  | P /*entity*/ q = {42 /*value*/};

// queue_injection from a block and from a helper into a namespace; a macro
// call in the queued tokens is one level deeper; what a macro's evaluation
// queues comes before the macro's record, one level deeper.
consteval seq one(seq, seq) { return ^^{ 1 }; }

namespace target {}

consteval void helper(info n) {
  std::meta::queue_injection(n, ^^{ int from_helper = one!(); });
}

consteval {
  std::meta::queue_injection(^^{ int queued = 2; });
  helper(^^target);
}
// CHECK-NEXT:#6 queue_injection <consteval-block> at {{.*}}:72:3
// CHECK-NEXT:  | int queued = 2;
// CHECK-NEXT:#7 queue_injection helper -> target at {{.*}}:68:3
// CHECK-NEXT:  | int from_helper = one!();
// CHECK-NEXT:  #8 macro:raw one at {{.*}}:68:55
// CHECK-NEXT:    | 1

struct C {
  consteval {
    std::meta::immediate_injection(^^{ int imm = 3; });
  }
};
// CHECK-NEXT:#9 immediate_injection <consteval-block> at {{.*}}:84:5
// CHECK-NEXT:  | int imm = 3;

consteval seq queuer(seq, seq) {
  std::meta::queue_injection(^^target, ^^{ int from_macro; });
  return ^^{};
}
consteval {
  queuer!();
}
// CHECK-NEXT:  #10 queue_injection queuer -> target at {{.*}}:91:3
// CHECK-NEXT:    | int from_macro;
// CHECK-NEXT:#11 macro:raw queuer at {{.*}}:95:3
// CHECK-NOT:{{.}}
