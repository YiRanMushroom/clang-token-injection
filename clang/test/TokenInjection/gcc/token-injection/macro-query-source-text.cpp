// Converted from gcc/testsuite/g++.dg/token-injection/macro-query-source-text.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §3.2, project form (raw-token macro) — source_text_of(ts) is the spelling of a macro argument as written at the invocation
// PROJECT DESIGN (milestones-r1.md M5): the query takes the
// std::meta::token_sequence a macro received as an argument (the paper's
// takes the reflection of a typed parameter's expression).
// TODO(api): assumed signature
//   consteval auto source_text_of(token_sequence) -> string_view;

#include <meta>
#include <gtl/tokens>
#include <string_view>
#include <utility>
#include <vector>

using seq = std::meta::token_sequence;
using namespace std::literals;

// As in §3.2: a string-literal token.
consteval auto text(seq, seq e) -> seq {
    return ^^{ \(std::meta::str_lit(source_text_of(e))) };
} consteval text!(...) = text;

// The string_view interpolated directly: a value token (§2, dispatch case 4).
consteval auto text_value(seq, seq e) -> seq {
    return ^^{ \(std::meta::str_lit(source_text_of(e))) };
} consteval text_value!(...) = text_value;

int f();
int g();
struct Point { int x, y; };

static_assert(text!(f() == g()) == "f() == g()"sv);
static_assert(text!(42) == "42"sv);
static_assert(text!(f) == "f"sv);
static_assert(text!(Point{3, 2}.x) == "Point{3, 2}.x"sv);
static_assert(text!(2L) == "2L"sv);
static_assert(text_value!(f() + 1) == "f() + 1"sv);

// The argument is raw tokens: it need not be an expression, or valid at all.
static_assert(text!(if volatile or) == "if volatile or"sv);
// (`text!()` passes zero arguments under the current default, so it does not
// reach text(seq) at all: see the DECISION NEEDED in m4 on empty invocations.)

// Asking for the text does not evaluate (or even parse) the argument.
static_assert(sizeof(text!(f())) == sizeof("f()"));

// A piece obtained with split_commas has its own text; the comma belongs to
// neither piece.
// DECISION NEEDED: source_text_of a piece cut out of a macro argument by split_commas or subseq.
// Assumed: works when the piece is a contiguous run of the argument's tokens.
consteval auto second_text(seq, seq args_) -> seq { auto parts_ = gtl::split_commas(args_); seq b = parts_[1];
    return ^^{ \(std::meta::str_lit(source_text_of(b))) };
} consteval second_text!(...) = second_text;
static_assert(second_text!(f(1, 2), g()) == "g()"sv);

// Braces are not stripped; the text is that of what the macro received.
static_assert(second_text!(x, {std::pair<int>}) == "{std::pair<int>}"sv);

// The text and the tokens together.
consteval auto named(seq, seq e) -> seq {
    return ^^{ std::pair{ \(std::meta::str_lit(source_text_of(e))), (\(e)) } };
} consteval named!(...) = named;
static_assert(named!(1 + 2).first == "1 + 2"sv);
static_assert(named!(1 + 2).second == 3);

// DECIDED (M5): the text exactly as written, from the first character of
// the first token to the last character of the last one: whitespace,
// newlines and comments in between included.  If a token comes from a
// preprocessor macro, the text is that of the tokens after preprocessing
// (spaced as display_string_of does).  If the tokens are not one piece of
// source text, std::meta::exception is thrown (user, 2026-12-02).
#define TWO 2
static_assert(text!(f()   ==   g()) == "f()   ==   g()"sv);
static_assert(text!(  f() /* c */ == g()  /* d */ ) == "f() /* c */ == g()"sv);
static_assert(text!(f() ==
                    g()) == "f() ==\n                    g()"sv);
static_assert(text!(1 /* one */ + TWO) == "1 + 2"sv);
static_assert(text!(1+2) == "1+2"sv);

// DECISION NEEDED: source_text_of versus display_string_of — are they the same for a macro argument?
// display_string_of(ts) (§2.3) rebuilds text from tokens and its spacing is shown
// only by example; source_text_of is "the argument's spelling".  Assumed:
// they may differ in whitespace only, so nothing is asserted beyond that
// both exist.
consteval auto both(seq, seq e) -> seq {
    std::string_view a = source_text_of(e);
    std::string_view b = display_string_of(e);
    return a.empty() == b.empty() ? ^^{ true } : ^^{ false };
} consteval both!(...) = both;
static_assert(both!(f() == g()));

// DECISION NEEDED: source_text_of a sequence that is not a macro argument
// A sequence written as a literal, built by `+`, sliced with subseq, or
// passed by an ordinary call without `!` has no single invocation to take
// text from.  Assumed: a slice of an argument and a whole literal still
// have source text (contiguous source range); a concatenation does not and
// the call is not a constant expression.
consteval auto lhs_text(seq, seq e) -> seq {            // text of the first token only
    return ^^{ \(std::meta::str_lit(source_text_of(e.subseq(0, 1)))) };
} consteval lhs_text!(...) = lhs_text;
static_assert(lhs_text!(alpha + beta) == "alpha"sv);
constexpr std::string_view lit_text = source_text_of(^^{ a  +  b });
static_assert(lit_text == "a  +  b"sv);
// DECIDED (user, 2026-12-02): not one piece of source text: an exception.
consteval bool no_text(seq s) {
    try { (void) source_text_of(s); } catch (std::meta::exception&) { return true; }
    return false;
}
static_assert(no_text(^^{ a } + ^^{ b }));
static_assert(no_text(^^{ a + b }.subseq(0, 1) + ^^{ a + b }.subseq(2, 1)));
static_assert(!no_text(^^{ a + b }.subseq(0, 2)));

// DECISION NEEDED: source_text_of an argument that contains a macro invocation
// Assumed: the text as written at the call site, not the expansion.
static_assert(text!(text_value!(f()).size()) == "text_value!(f()).size()"sv);
