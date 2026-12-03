// Converted from gcc/testsuite/g++.dg/token-injection/split-commas.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §3.12 — the user-written split_commas / is / expand helpers of the using_ example, as plain consteval functions over literals
// The helpers are the paper's, verbatim.  They need only the M2 token API; the
// `using_!` macro that calls them is m4/exit-using.C.  The body of that macro
// is reproduced here as an ordinary function so the tokens can be compared.

#include <algorithm>
#include <meta>
#include <ranges>
#include <vector>

namespace using_detail {
using namespace std::meta;

consteval auto is(token t, punctuator p) -> bool {
    return token_kind_of(t) == token_kind::punctuator
        and punctuator_of(t) == p;
}

// Split at top-level commas.
consteval auto split_commas(auto&& r) -> std::vector<token_sequence> {
    auto out = std::vector<token_sequence>(1);
    int depth = 0;
    for (token t : r) {
        if (token_kind_of(t) == token_kind::punctuator) {
            switch (punctuator_of(t)) {
            case punctuator::left_paren:
            case punctuator::left_square:
            case punctuator::left_brace:
                ++depth;
                break;
            case punctuator::right_paren:
            case punctuator::right_square:
            case punctuator::right_brace:
                --depth;
                break;
            case punctuator::comma:
                if (depth == 0) {
                    out.emplace_back();
                    continue;
                }
                break;
            default:
                break;
            }
        }
        out.back() += t;
    }
    return out;
}

consteval auto expand(token_sequence item,
                      token_sequence prefix,
                      token_sequence& out) -> void {
    auto lb = std::ranges::find_if(item, [](token t) {
        return is(t, punctuator::left_brace);
    });
    if (lb == item.end()) {
        out += ^^{ using \(prefix) \(item); };
        return;
    }

    // std::constexpr_error_str (P2758R5) is added to <meta> by this
    // branch.  Neither error path is taken in this file.
    if (lb == item.begin() or not is(lb[-1], punctuator::colon_colon)) {
        std::constexpr_error_str("using_", "a group must follow '::'");
    }
    if (not is(item.back(), punctuator::right_brace)) {
        std::constexpr_error_str("using_", "nothing may follow a group");
    }

    token_sequence head = prefix + token_sequence(std::ranges::subrange(item.begin(), lb));
    for (token_sequence inner : split_commas(std::ranges::subrange(lb + 1, item.end() - 1))) {
        expand(inner, head, out);
    }
}
}  // namespace using_detail

using std::meta::token_sequence;

// The body of `__macro using_(std::meta::token_sequence names)`.
consteval token_sequence using_tokens(token_sequence names) {
    auto out = ^^{ };
    for (auto item : using_detail::split_commas(names)) {
        using_detail::expand(item, ^^{}, out);
    }
    return out;
}

// --- is ---
static_assert(using_detail::is((^^{ :: })[0], std::meta::punctuator::colon_colon));
static_assert(!using_detail::is((^^{ a })[0], std::meta::punctuator::colon_colon));

// --- split_commas ---
consteval bool split_is(token_sequence in, std::vector<token_sequence> expected) {
    return using_detail::split_commas(in) == expected;
}
static_assert(split_is(^^{ a, b, c }, {^^{ a }, ^^{ b }, ^^{ c }}));
static_assert(split_is(^^{ a }, {^^{ a }}));
static_assert(split_is(^^{ }, {^^{ }}));                              // one empty piece
static_assert(split_is(^^{ a, }, {^^{ a }, ^^{ }}));                  // trailing comma: empty last piece
static_assert(split_is(^^{ , }, {^^{ }, ^^{ }}));
// Commas inside ( ) [ ] { } are not split points.
static_assert(split_is(^^{ f(a, b), c }, {^^{ f(a, b) }, ^^{ c }}));
static_assert(split_is(^^{ x[i, j], {1, 2}, y }, {^^{ x[i, j] }, ^^{ {1, 2} }, ^^{ y }}));
static_assert(split_is(^^{ inner::{c, d}, e }, {^^{ inner::{c, d} }, ^^{ e }}));
// Angle brackets are not brackets for this purpose: a token-level splitter
// cannot know that `<` opens a template argument list.
static_assert(split_is(^^{ std::pair<int, int> }, {^^{ std::pair<int }, ^^{ int> }}));
// It accepts any range of tokens, not only a token_sequence.
consteval bool split_subrange() {
    token_sequence item = ^^{ { a , b } };
    auto parts = using_detail::split_commas(std::ranges::subrange(item.begin() + 1, item.end() - 1));
    return parts.size() == 2 && parts[0] == ^^{ a } && parts[1] == ^^{ b };
}
static_assert(split_subrange());

// --- the whole expansion, for the three invocations the paper shows ---
static_assert(using_tokens(^^{ std::chrono::{nanoseconds, time_point, system_clock} }) == ^^{
    using std::chrono::nanoseconds;
    using std::chrono::time_point;
    using std::chrono::system_clock;
});
static_assert(using_tokens(^^{ lib::{a, b} }) == ^^{ using lib::a; using lib::b; });
static_assert(using_tokens(^^{ ::lib::{inner::{c, d}, e} }) == ^^{
    using ::lib::inner::c;
    using ::lib::inner::d;
    using ::lib::e;
});
// No group: one using-declaration per top-level item.
static_assert(using_tokens(^^{ lib::a }) == ^^{ using lib::a; });
static_assert(using_tokens(^^{ lib::a, lib::b }) == ^^{ using lib::a; using lib::b; });
