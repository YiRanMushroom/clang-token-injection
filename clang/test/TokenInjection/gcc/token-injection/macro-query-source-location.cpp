// Converted from gcc/testsuite/g++.dg/token-injection/macro-query-source-location.C by dg2lit.py
//
// P4380R1 §3.2, project form (raw-token macro) — source_location_of(ts) is the location of a macro argument at the invocation; its line and file name are interpolated
// PROJECT DESIGN (milestones-r1.md M5): the query takes the
// std::meta::token_sequence a macro received as an argument.
// TODO(api): assumed signature
//   consteval auto source_location_of(token_sequence) -> source_location;

#include <concepts>
#include <meta>
#include <gtl/tokens>
#include <source_location>
#include <string_view>
#include <vector>

using seq = std::meta::token_sequence;

// As in §3.2: computed in the body.  \( ) takes no values and a
// std::source_location is not structural, so its parts are inserted: the
// line as the reflection of a constant, the file name as a string literal.
consteval auto loc(seq, seq e) -> seq {
    auto const sloc = source_location_of(e);
    return ^^{ \(std::meta::reflect_constant(sloc.line())) };
}
consteval auto file(seq, seq e) -> seq {
    return ^^{ \(std::meta::str_lit(source_location_of(e).file_name())) };
}

int f();

static_assert(loc!(f()) == __LINE__);
static_assert(std::string_view(file!(f())) == __FILE__);

// The location is the argument's: not the macro's definition, not the place
// where the returned literal is written.
constexpr unsigned macro_def_line = __LINE__;
consteval auto line_of(seq, seq e) -> seq {
    return ^^{ \(std::meta::reflect_constant(source_location_of(e).line())) };
}
static_assert(line_of!(1) == __LINE__);
static_assert(line_of!(1) != macro_def_line + 2);

// An argument that starts on a later line than the macro name: the location
// is that of its first token.
constexpr unsigned l1 = line_of!(
    f() + 1);
static_assert(l1 == __LINE__ - 1);

// Usable in the body as an ordinary value.
consteval auto on_line_10_or_later(seq, seq e) -> seq {
    return source_location_of(e).line() >= 10 ? ^^{ true } : ^^{ false };
}
static_assert(on_line_10_or_later!(f()));

// Each argument has its own location, and so does a slice of one.
consteval auto second_line(seq, seq args_) -> seq { auto parts_ = gtl::split_commas(args_); seq b = parts_[1];
    return ^^{ \(std::meta::reflect_constant(source_location_of(b).line())) };
}
constexpr unsigned l2 = second_line!(f(),
                                     f());
static_assert(l2 == __LINE__ - 1);

consteval auto last_token_line(seq, seq e) -> seq {
    return ^^{ \(std::meta::reflect_constant(source_location_of(e.subseq(e.size() - 1)).line())) };
}
constexpr unsigned l3 = last_token_line!(f() +
                                         f);
static_assert(l3 == __LINE__ - 1);

// TODO(api): column() and function_name() of the result are not shown by the
// paper.  Assumed for function_name: the function containing the invocation.

// DECISION NEEDED: source_location_of a sequence that is not a macro argument
// Assumed: a literal has the location of its first token (so the query is a
// property of the tokens, not of "being an argument"); an empty sequence
// and a concatenation of pieces from different places have none and the
// call is not a constant expression.
constexpr unsigned lit_line = source_location_of(^^{ a b }).line();
static_assert(lit_line == __LINE__ - 1);
// DECIDED (M5): an empty sequence has the default source_location.
constexpr auto no_loc = source_location_of(^^{ });
static_assert(no_loc.line() == 0);

// DECISION NEEDED: location of a token that came through another macro's expansion
// `outer!(x)` returns tokens containing `line_of!(...)` whose argument
// tokens were written in outer's body.  Assumed: the location is where the
// token was written (outer's literal), as §2.11 does for diagnostics.
constexpr unsigned outer_body_line = __LINE__ + 2;
consteval auto outer(seq, seq) -> seq {
    return ^^{ line_of!(1) };
}
static_assert(outer!() == outer_body_line);

// RUN lines at the end: the test depends on its line numbers
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
