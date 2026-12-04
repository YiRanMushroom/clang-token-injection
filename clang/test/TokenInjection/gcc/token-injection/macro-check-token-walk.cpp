// Converted from gcc/testsuite/g++.dg/token-injection/macro-check-token-walk.C by dg2lit.py
//
// P4380R1 §3.2, project form (raw-token macro) — check!(a == b) on raw tokens: reports the argument's text and location and decomposes a top-level comparison found in its tokens
// PROJECT DESIGN (milestones-r1.md M4/M5): a macro is an ordinary
// consteval function over std::meta::token_sequence; `check!(e)` passes the
// raw tokens of `e`.  Raw tokens are not an expression, so the paper's
// is_binary_operation / operator_of / operands_of do not apply to them (they
// are not provided at all; milestones-r1.md 不做): the comparison is found by walking the tokens, and the operands are
// evaluated once because the expansion binds them to references itself.
// The paper's form (`template <class T> __macro check(T&& cond)`) is in
// not-planned/paper-macro-forms.C.  This file shows how far raw tokens go;
// the M5 exit is the simpler exit-assert-text.C.
// Adapted: `do { ... } while (false)` instead of a P2806 do expression,
// completed by the `;` after the invocation; check_fail records into globals
// instead of printing.

#include <cstddef>
#include <meta>
#include <optional>
#include <source_location>
#include <string_view>
#include <utility>

using std::meta::token;
using std::meta::token_sequence;

// True if `t` is one of the tokens of `set`.
// (sequence == token is §4.1; the criterion for alternative tokens such as
// `and` versus `&&` is open, so both spellings are listed below.)
consteval auto one_of(token t, token_sequence set) -> bool {
    for (token s : set)
        if (token_sequence{s} == t) return true;
    return false;
}

// Index of the single top-level comparison operator of `e`, or npos.
// "Top level" is bracket depth 0 for ( ) [ ] { }.  `<` and `>` are not
// decomposed: tokens alone cannot tell them from template brackets
// (`std::pair<int, int>{1, 2}.second == 2`).  If an operator of lower
// precedence than a comparison appears at top level the whole thing is not
// a comparison (`a == b and c`).
consteval auto comparison_at(token_sequence e) -> std::size_t {
    using std::meta::punctuator;
    std::size_t found = token_sequence::npos;
    int depth = 0;
    for (std::size_t i = 0; i < e.size(); ++i) {
        token t = e[i];
        if (token_kind_of(t) == std::meta::token_kind::punctuator) {
            switch (punctuator_of(t)) {
            case punctuator::left_paren:
            case punctuator::left_square:
            case punctuator::left_brace:
                ++depth;
                continue;
            case punctuator::right_paren:
            case punctuator::right_square:
            case punctuator::right_brace:
                --depth;
                continue;
            default:
                break;
            }
        }
        if (depth != 0) continue;
        if (one_of(t, ^^{ && || and or ? = , })) return token_sequence::npos;
        if (one_of(t, ^^{ == != <= >= })) {
            if (found != token_sequence::npos) return token_sequence::npos;   // a == b == c
            found = i;
        }
    }
    if (found == 0 or found + 1 == e.size()) return token_sequence::npos;
    return found;
}

int failures = 0;
int decomposed = 0;
std::string_view last_text;
std::string_view last_op;
unsigned last_line = 0;
long last_lhs = 0, last_rhs = 0;

template <class T, class U>
auto check_fail(char const* text, char const* file, unsigned line, T const& lhs, char const* op, U const& rhs) -> void {
    ++failures;
    ++decomposed;
    last_text = text;
    last_line = line;
    (void) file;
    last_lhs = static_cast<long>(lhs);
    last_op = op;
    last_rhs = static_cast<long>(rhs);
}

template <class T>
auto check_fail(char const* text, char const* file, unsigned line, T const&) -> void {
    ++failures;
    last_text = text;
    last_line = line;
    (void) file;
    last_op = "";
}

consteval auto check(token_sequence, token_sequence cond) -> token_sequence {
    // TODO(api): source_text_of(token_sequence) -> string_view and
    // source_location_of(token_sequence) -> source_location, valid for a
    // sequence that is a macro argument (query-source-text.C,
    // query-source-location.C).
    auto const text = std::meta::str_lit(source_text_of(cond));
    auto const sloc = source_location_of(cond);
    auto const sloc_file = std::meta::str_lit(sloc.file_name());
    auto const sloc_line = std::meta::reflect_constant(sloc.line());

    // The expansion is unhygienic (raw tokens): its locals use names an
    // argument is unlikely to mention.  See raw-args-pitfalls.C.
    if (std::size_t at = comparison_at(cond); at != token_sequence::npos) {
        token op = cond[at];
        char const* op_text = display_string_of(op).data();
        return ^^{
            do {
                auto&& check_lhs_ = (\(cond.subseq(0, at)));
                auto&& check_rhs_ = (\(cond.subseq(at + 1)));
                if (not (static_cast<decltype(check_lhs_)&&>(check_lhs_)
                         \(op)
                         static_cast<decltype(check_rhs_)&&>(check_rhs_))) {
                    ::check_fail(\(text), \(sloc_file), \(sloc_line), check_lhs_, \(std::meta::str_lit(op_text)), check_rhs_);
                }
            } while (false)
        };
    }

    return ^^{
        do {
            auto&& check_expr_ = (\(cond));
            if (!static_cast<bool>(check_expr_)) {
                ::check_fail(\(text), \(sloc_file), \(sloc_line), check_expr_);
            }
        } while (false)
    };
}

// The walk itself, checked on literals (no macro involved).
static_assert(comparison_at(^^{ f() == g() }) == 3);
static_assert(comparison_at(^^{ a }) == token_sequence::npos);
static_assert(comparison_at(^^{ (a == b) }) == token_sequence::npos);
static_assert(comparison_at(^^{ a == b and c }) == token_sequence::npos);
static_assert(comparison_at(^^{ a < b }) == token_sequence::npos);
static_assert(comparison_at(^^{ v[i == 0] >= 2 }) == 6);

int calls_f = 0, calls_g = 0;
int f() { ++calls_f; return 1; }
int g() { ++calls_g; return 2; }

int main() {
    // Passing checks: nothing recorded, operands evaluated exactly once
    // (by the expansion's own bindings, not by any language guarantee).
    check!(f() == 1);
    check!(f() <= g());
    if (failures != 0 || calls_f != 2 || calls_g != 1) __builtin_abort();

    // Failing comparison: decomposed.
    check!(f() == g()); unsigned line1 = __LINE__;
    if (failures != 1 || decomposed != 1) __builtin_abort();
    if (calls_f != 3 || calls_g != 2) __builtin_abort();
    if (last_text != "f() == g()") __builtin_abort();
    if (last_op != "==") __builtin_abort();
    if (last_lhs != 1 || last_rhs != 2) __builtin_abort();
    if (last_line != line1) __builtin_abort();

    check!(g() <= f());
    if (failures != 2 || decomposed != 2 || last_op != "<=" || last_lhs != 2 || last_rhs != 1)
        __builtin_abort();

    // Not a comparison at top level: the plain path.
    std::optional<int> none;
    check!(none);
    if (failures != 3 || decomposed != 2) __builtin_abort();
    if (last_text != "none" || last_op != "") __builtin_abort();

    bool flag = true;
    check!(flag);
    check!(flag and f() == 1);
    check!((f() == 1));
    check!(f() < g());                       // `<` is never decomposed
    if (failures != 3) __builtin_abort();

    // Operands are parenthesized by the macro, so lower-precedence pieces
    // on either side stay together.
    int a = 5, b = 5;
    check!(a + 1 == b + 1);
    check!(a | 1 == b | 1);                  // read as (a | 1) == (b | 1), unlike C++
    if (failures != 3) __builtin_abort();
    check!(a == b + 1);
    if (failures != 4 || last_lhs != 5 || last_rhs != 6) __builtin_abort();

    // One statement: usable as the body of an if/else.
    if (flag) check!(a == b); else check!(false);
    if (failures != 4) __builtin_abort();

    // The whole bracket contents are the one condition: commas need no
    // wrapping, whether inside braces or inside < >.
    check!(std::pair{1, 2}.second == 2);
    check!(std::pair<int, int>{1, 2}.second == 2);
    if (failures != 4) __builtin_abort();
}

// RUN lines at the end: the test depends on its line numbers
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
