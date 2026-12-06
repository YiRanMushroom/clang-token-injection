// Converted from gcc/testsuite/g++.dg/token-injection/macro-invoke-brackets.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §3.9, project form (raw-token macro) — a macro can be invoked with ( ), [ ] or { }; the bracket kind makes no difference to what the macro receives
// "Macro invocation can use any bracket ... For macro invocations with braces
// (but not parentheses or square brackets), a trailing comma can be supplied."
// PROJECT DESIGN (milestones-r1.md, M4): the three forms are the same
// sugar for one function call; `args` is everything between the brackets,
// unsplit.  The paper's trailing-comma rule belongs to its compiler-side
// splitting, which the project does not have: a trailing comma is simply a
// token of `args`, and a macro that splits decides what it means.

#include <meta>
#include <vector>

// Raw-token macros receive everything between the brackets as ONE sequence;
// a macro that wants several arguments splits it itself.  M5 provides
// std::meta::my_split_commas; M4 tests carry their own (P4380R1 §3.12).
consteval auto my_split_commas(std::meta::token_sequence r) -> std::vector<std::meta::token_sequence> {
    using namespace std::meta;
    auto out = std::vector<token_sequence>(1);
    int depth = 0;
    for (token t : r) {
        if (token_kind_of(t) == token_kind::punctuator) {
            switch (punctuator_of(t)) {
            case punctuator::left_paren: case punctuator::left_square: case punctuator::left_brace:
                ++depth; break;
            case punctuator::right_paren: case punctuator::right_square: case punctuator::right_brace:
                --depth; break;
            case punctuator::comma:
                if (depth == 0) { out.emplace_back(); continue; }
                break;
            default: break;
            }
        }
        out.back() += t;
    }
    return out;
}

using seq = std::meta::token_sequence;

consteval auto identity(seq, seq arg) -> seq { return arg; } consteval identity!(...) = identity;
consteval auto add(seq, seq args_) -> seq { auto parts_ = my_split_commas(args_); seq a = parts_[0]; seq b = parts_[1]; return ^^{ ((\(a)) + (\(b))) }; } consteval add!(...) = add;
consteval auto count(seq, seq arg) -> seq { return ^^{ \(std::meta::reflect_constant(arg.size())) }; } consteval count!(...) = count;

static_assert(identity!(1 + 2) == 3);
static_assert(identity![1 + 2] == 3);
static_assert(identity!{1 + 2} == 3);

static_assert(add!(1, 2) == 3);
static_assert(add![1, 2] == 3);
static_assert(add!{1, 2} == 3);

// The delimiters are not part of the argument, whichever kind is used.
static_assert(count!(a b) == 2);
static_assert(count![a b] == 2);
static_assert(count!{a b} == 2);

// The closing delimiter is the one that matches the opening one; the other
// kinds are argument tokens when nested.
static_assert(count![ ( ) { } ] == 4);
static_assert(count!{ ( ) [ ] } == 4);

// Nothing is stripped: braces inside are tokens of `args`.
static_assert(count!{ {a b} } == 4);
static_assert(count!( {a b} ) == 4);
static_assert(count!{ {a} {b} } == 6);
// Commas are tokens too.
static_assert(count!(a, b) == 3);
static_assert(count!() == 0);

// A trailing comma reaches the macro in every bracket form.  This `add`
// uses my_split_commas, which yields an empty last piece.
static_assert(count!{a,} == 2);
static_assert(count!(a,) == 2);
// (An expansion in expression position is one complete expression, so
// `identity!{7,} 8` is an error: macro-neg-incomplete-expr.C.)
constexpr int e1 = add!(1, 2,);               // still `1 + 2`: add reads pieces 0 and 1 only
static_assert(e1 == 3);

// Mismatched delimiters.
// clang: the argument is also unterminated (GCC reports both errors on this
// line). It takes the rest of the file, so the declaration has no ';' at the
// end of the file.
constexpr int e4 = identity!(1];  // expected-error 2 {{}}
// expected-error@* {{expected ';' after top level declarator}}

// All three kinds work in statement and declaration position too.
consteval auto decl(seq, seq d) -> seq { return ^^{ constexpr \(d); }; } consteval decl!(...) = decl;
decl!(int p = 1);
decl![int q = 2];
decl!{int r = 3};
static_assert(p + q + r == 6);
