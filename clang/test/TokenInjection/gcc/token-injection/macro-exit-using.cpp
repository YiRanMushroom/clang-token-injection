// Converted from gcc/testsuite/g++.dg/token-injection/macro-exit-using.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §3.12, project form (raw-token macro) — M4 exit: using_!(lib::{a, b}); grouped using-declarations, parsed by the macro itself
// PROJECT DESIGN (milestones-r1.md, M4): `using_` is an ordinary consteval
// function with the fixed macro signature (receiver, args) (the paper's
// `__macro`: not-planned/paper-macro-forms.C); the helpers are as written in
// the paper.  The compiler passes everything between the brackets as one
// sequence; all splitting, at top level and inside the groups, is done by the
// macro's own split_commas.
// Needs the M2 token API: iteration, token_kind_of, punctuator_of, `+`, `+=`,
// construction from a range of tokens, pointer iterators (`lb[-1]`,
// `item.end() - 1`).

#include <algorithm>
#include <chrono>
#include <concepts>
#include <initializer_list>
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
    // TODO(api): std::constexpr_error_str is P2758; depends on the baseline.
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

// As in the paper: one sequence, split by the macro's own split_commas.
consteval auto using_(std::meta::token_sequence, std::meta::token_sequence names)
    -> std::meta::token_sequence {
    auto out = ^^{ };
    for (std::meta::token_sequence item : using_detail::split_commas(names)) {
        using_detail::expand(item, ^^{}, out);
    }
    return out;
} consteval using_!(...) = using_; consteval using_!(this auto&&, ...) = using_;

// The paper's uses.
using_!(std::chrono::{nanoseconds, time_point, system_clock});

static_assert(time_point<system_clock, nanoseconds>(nanoseconds(100)).time_since_epoch().count() == 100);

namespace lib {
    constexpr int a = 1, b = 2;
    namespace inner {
        constexpr int c = 3, d = 4;
    }
    constexpr int e = 5;
} // namespace lib

using_!(lib::{a, b});
using_!(::lib::{inner::{c, d}, e});

static_assert(a + b + c + d + e == 15);

// Additional: no group at all, a one-element group, block scope.
namespace lib2 { constexpr int p = 1, q = 2, r = 4; }
namespace user {
  using_!(lib2::p);
  using_!(lib2::q);
  using_!(lib2::{r});
  static_assert(p + q + r == 7);
}
// Several top-level items: split by the macro.
namespace user2 {
  using_!(lib2::p, lib2::{q, r});
  static_assert(p + q + r == 7);
}
constexpr int f() {
  using_!(lib2::{p, q});
  return p + q;
}
static_assert(f() == 3);
