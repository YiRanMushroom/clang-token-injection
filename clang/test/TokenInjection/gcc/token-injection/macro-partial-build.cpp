// Converted from gcc/testsuite/g++.dg/token-injection/macro-partial-build.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2, project form (raw-token macro) — a macro that builds its expansion piecewise from sequences that are unbalanced in ( )
// Parentheses need not balance inside a token sequence; only the final
// expansion has to parse.  Uses `+=` and `subseq` from M2.  PROJECT DESIGN
// (milestones-r1.md, M4): the macro is an ordinary consteval function.

#include <meta>
#include <string_view>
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

constexpr int total_len(std::string_view fmt, auto... v) { return fmt.size() + (0 + ... + v); }

// call_with!(fmt, (a, b, ...)): the second argument is a parenthesized list,
// so its commas are nested and it reaches the macro as one sequence.
consteval auto call_with(std::meta::token_sequence, std::meta::token_sequence args_) -> std::meta::token_sequence { auto parts_ = my_split_commas(args_); std::meta::token_sequence fmt = parts_[0]; std::meta::token_sequence args = parts_[1];
  auto tok = ^^{
    // NB: there's no close paren yet
    ::total_len(\(fmt)
  };

  // strip the outer ( ) of `args`
  std::meta::token_sequence inner = args.subseq(1, args.size() - 2);
  if (not inner.empty()) {
    tok += ^^{ , };
    tok += inner;
  }

  // now finally here's our close paren
  tok += ^^{ ) };
  return tok;
} consteval call_with!(...) = call_with;

constexpr int x = 10, y = 20;
static_assert(call_with!("x={} y={}", (x, y + 1)) == 9 + 10 + 21);
static_assert(call_with!("", ()) == 0);
