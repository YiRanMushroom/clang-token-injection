// Converted from gcc/testsuite/g++.dg/token-injection/dump-injection-queue.C by dg2lit.py
// XFAIL: *
// clang: needs at_runtime (T4-RUNTIME); the log itself: TokenInjection/dump/injection-log.cpp.
// DG2LIT-MANUAL: dg-final scan-lang-dump (dump/assembler scan)
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// -fdump-lang-injection (IMPLEMENTATION_NOTES, "Dumps"): queue_injection,
// immediate_injection and at_runtime are recorded where they are called,
// with the function that called them (or <consteval-block>) and the
// target; what the injected tokens expand is one level deeper.

#include <meta>

using seq = std::meta::token_sequence;
using std::meta::info;

consteval seq one (seq, seq) { return ^^{ 1 }; }

namespace target { }

consteval void helper (info ns)
{
  std::meta::queue_injection (ns, ^^{ int from_helper = one!(); });
}

consteval {
  std::meta::queue_injection (^^{ int queued = 2; });
  helper (^^target);
}

struct C {
  consteval {
    std::meta::immediate_injection (^^{ int imm = 3; });
  }
};

consteval {
  std::meta::at_runtime (^^{ (void) 0; });
}

// dg2lit: was { dg-final { scan-lang-dump {\n#[0-9]+ queue_injection <consteval-block> at [^\n]*:23:30\n  \| int queued = 2;\n} "injection" } }
// dg2lit: was { dg-final { scan-lang-dump {\n#[0-9]+ queue_injection helper -> target at [^\n]*:19:30\n  \| int from_helper = one!\(\);\n} "injection" } }
// The expansion of one!() in the injected tokens is nested.
// dg2lit: was { dg-final { scan-lang-dump {\n  #[0-9]+ macro:raw one at [^\n]*:19:57\n    \| 1\n} "injection" } }
// dg2lit: was { dg-final { scan-lang-dump {\n#[0-9]+ immediate_injection <consteval-block> at [^\n]*:29:36\n  \| int imm = 3;\n} "injection" } }
// dg2lit: was { dg-final { scan-lang-dump {\n#[0-9]+ at_runtime <consteval-block> -> :: at [^\n]*:34:25\n  \| \(void\) 0;\n} "injection" } }
