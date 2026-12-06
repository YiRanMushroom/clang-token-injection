// Converted from gcc/testsuite/g++.dg/token-injection/macro-exit-define-op.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §3.6, project form (raw-token macro) — M4 exit: define_op!(left_shift, x << y); a declaration macro with two arguments
// PROJECT DESIGN (milestones-r1.md, M4): `define_op` and `fwd` are ordinary
// consteval functions; the bodies are the paper's (its `__macro` declarations:
// not-planned/paper-macro-forms.C).  The expansion contains `fwd!(l)` inside a
// member template: arguments are tokens, so it expands when the expansion is
// parsed (exit-fwd.C).  Uses the M2 token API (`size`, indexing,
// `token_kind_of`).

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

consteval auto fwd(std::meta::token_sequence, std::meta::token_sequence toks) -> std::meta::token_sequence {
    return ^^{ static_cast<decltype(\(toks))&&>(\(toks)) };
} consteval fwd!(...) = fwd;

consteval auto define_op(std::meta::token_sequence, std::meta::token_sequence args_) -> std::meta::token_sequence { auto parts_ = my_split_commas(args_); std::meta::token_sequence name = parts_[0]; std::meta::token_sequence pattern = parts_[1];
    // id op id
    if (pattern.size() == 3) {
        return ^^{
            struct \(name) {
                template <class L, class R>
                constexpr decltype(auto) operator()(L&& l, R&& r) const {
                    return fwd!(l) \(pattern[1]) fwd!(r);
                }
            };
        };
    }

    // id op or op id
    auto body = token_kind_of(pattern[0]) == std::meta::token_kind::identifier
        ? ^^{ fwd!(x) \(pattern[1]) }
        : ^^{ \(pattern[0]) fwd!(x) };

    return ^^{
        struct \(name) {
            template <class T>
            constexpr decltype(auto) operator()(T&& x) const {
                return \(body);
            }
        };
    };
} consteval define_op!(...) = define_op; consteval define_op!(this auto&&, ...) = define_op;

// None of the arguments is a valid expression here: `x` and `y` are not
// declared, `left_shift` neither.
define_op!(left_shift, x << y);
define_op!(negate, -x);
define_op!(post_inc, x++);

static_assert(left_shift{}(1, 4) == 16);
static_assert(negate{}(1) == -1);

constexpr int post() {
  int i = 5;
  int old = post_inc{}(i);
  return old * 10 + i;
}
static_assert(post() == 56);

// In a namespace and in a class as well.
namespace ops { define_op!(plus, a + b); }
static_assert(ops::plus{}(2, 3) == 5);

struct Holder {
  define_op!(logical_not, !v);
};
static_assert(Holder::logical_not{}(false));
