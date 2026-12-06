// Converted from gcc/testsuite/g++.dg/token-injection/macro-raw-args-pitfalls.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// P4380R1 §3.3, project form (raw-token macro) — what raw-token arguments do NOT guarantee: single evaluation, hygiene, precedence
// PROJECT DESIGN (milestones-r1.md M4, 不做): arguments are raw tokens,
// so the paper's guarantees for typed parameters are gone.  Each block shows
// the actual behaviour, names the paper's guarantee, and shows what the macro
// author does instead.  The paper's forms are in
// not-planned/paper-macro-forms.C.  The project's expression macro declarations
// (M8, m8/) add overloading by argument type but give none of these
// guarantees back: their impl receives raw tokens as well.

#include <meta>

using seq = std::meta::token_sequence;

// 1. Double evaluation.
// Paper §3.3: interpolating the same argument twice is an error ("expansion
// of expression macro would evaluate this argument more than once").
// Here: the tokens are pasted twice and evaluated twice, like a C macro.
// No diagnostic.
consteval auto twice(seq, seq e) -> seq {
    return ^^{ ((\(e)) + (\(e))) };
} consteval twice!(...) = twice;
// The author's fix: bind once.  (Adapted: an immediately-invoked lambda
// where the paper would use a P2806 do expression.)
consteval auto twice_once(seq, seq e) -> seq {
    return ^^{ [&] { auto&& v_ = (\(e)); return v_ + v_; }() };
} consteval twice_once!(...) = twice_once;

// 2. Never interpolated, never evaluated (paper §3.10) still holds, trivially:
// the tokens are simply dropped.  They are not even parsed.
consteval auto ignore(seq, seq) -> seq {
    return ^^{ 0 };
} consteval ignore!(...) = ignore;

// 3. Hygiene.
// Paper §3.2: typed macros are "partially hygienic": locals of the expansion
// cannot capture names in the argument.
// Here: they do (the paper says the same of its token_sequence macros, §3.4).
consteval auto plus_local(seq, seq e) -> seq {
    return ^^{ [&] { int tmp = 100; return tmp + (\(e)); }() };
} consteval plus_local!(...) = plus_local;

// 4. Precedence.
// Paper §3: `id!(1 + 2) * 3 == 9` because the interpolated token is the
// expression.  Here: the argument's tokens meet the expansion's tokens.
// (How the expansion as a whole meets the tokens AROUND the invocation is
// m4/precedence-pitfall.C.)
consteval auto times3(seq, seq e) -> seq {
    return ^^{ (\(e) * 3) };
} consteval times3!(...) = times3;
consteval auto times3_paren(seq, seq e) -> seq {
    return ^^{ ((\(e)) * 3) };
} consteval times3_paren!(...) = times3_paren;
static_assert(times3!(1 + 2) == 7);
static_assert(times3_paren!(1 + 2) == 9);

// 5. No conversion on the way in.
// Paper §3: `__macro id(int x)`, `decltype(id!(2L))` is int.
// Here: the tokens `2L` come back as they went in.
consteval auto same(seq, seq e) -> seq {
    return ^^{ (\(e)) };
} consteval same!(...) = same;
static_assert(__is_same(decltype(same!(2L)), long));

int counter = 0;
int next() { return ++counter; }
int never();     // declared, never defined

int main() {
    // 1.
    counter = 0;
    int a = twice!(next());              // next() + next()
    if (counter != 2 || a != 3) __builtin_abort();

    int i = 0;
    int b = twice!(i++);                 // (i++) + (i++): i advances by two
    if (i != 2) __builtin_abort();
    (void)b;

    counter = 0;
    int c = twice_once!(next());
    if (counter != 1 || c != 2) __builtin_abort();

    // 2.
    if (ignore!(never()) != 0) __builtin_abort();
    if (ignore!(this is not C++ at all +) != 0) __builtin_abort();

    // 3.
    int tmp = 1;
    if (plus_local!(tmp) != 200) __builtin_abort();      // the macro's tmp, not ours
    int other = 1;
    if (plus_local!(other) != 101) __builtin_abort();
}
