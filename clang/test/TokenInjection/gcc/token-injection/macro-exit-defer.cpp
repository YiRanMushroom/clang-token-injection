// Converted from gcc/testsuite/g++.dg/token-injection/macro-exit-defer.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// P4380R1 §3.11, project form (raw-token macro) — M4 exit: defer!{ ... }; a statement macro that expands to a scope guard
// PROJECT DESIGN (milestones-r1.md, M4): `defer` is an ordinary consteval
// function; the paper declares it with `__macro` (not-planned/paper-macro-forms.C).
// Adapted: the paper interpolates with `$body`; exit examples keep the `\(e)`
// spelling so that they do not depend on the `$` item of M2
// (m2/interp-dollar-*.C).  std::println is replaced by a recorded trace so
// that the order can be checked.

#include <meta>

template <class F>
struct scope_guard {
    F f;
    ~scope_guard() { f(); }
};

consteval auto defer(std::meta::token_sequence, std::meta::token_sequence body) -> std::meta::token_sequence {
    return ^^{
        auto _ = scope_guard([&]{ \(body); });
    };
} consteval defer!(...) = defer; consteval defer!(this auto&&, ...) = defer;

char trace[16];
int pos = 0;
void record(char c) { trace[pos++] = c; }

void paper_example() {
    record('A');
    defer!{
        record('d');
    };
    record('B');
}

void two_defers(int& out) {
    // Two expansions in one scope: `_` may be redeclared (C++26 placeholder),
    // and the guards run in reverse order.
    defer!{ record('1'); };
    defer!{ record('2'); out = 5; };
    record('C');
}

int main() {
    paper_example();
    int out = 0;
    two_defers(out);
    // The paper: "prints A, then deferred, then B" describes the source
    // order; the deferred body runs at scope exit, after B.
    const char expected[] = "ABdC21";
    for (int i = 0; i < 6; ++i)
        if (trace[i] != expected[i]) __builtin_abort();
    if (pos != 6 || out != 5) __builtin_abort();

    // The other bracket kinds work as well (§3.9).
    {
        defer!(record('p'));
        defer![record('s')];
    }
    if (pos != 8 || trace[6] != 's' || trace[7] != 'p') __builtin_abort();

    // The compiler does not split: a body with a top-level comma is still
    // the one `args` sequence.
    {
        int a = 0, b = 0;
        {
            defer!(a = 1, b = 2;);
            defer!{ a += 10, b += 10; };
        }
        if (a != 1 || b != 2) __builtin_abort();
    }
}
