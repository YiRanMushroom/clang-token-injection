// Converted from gcc/testsuite/g++.dg/token-injection/macro-assert-eq.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// P4380R1 §3.6, project form (raw-token macro) — M4 exit: assert_eq!(a, b), a statement macro that splits its tokens at the top-level comma itself
// PROJECT DESIGN (milestones-r1.md, M4).  `assert_eq!(x + 1, y);` expands
// the result of `assert_eq(^^{ }, ^^{ x + 1, y })`.  The arguments are raw
// tokens, hence the parentheses around each interpolation.  The expansion has
// no final `;`: the one written after the invocation completes the
// do-statement, which makes the invocation usable under if/else.
// The paper's assertion macro is `check` (§3.2): m5/exit-assert-text.C and
// m5/check-token-walk.C are the project's raw-token variants.

#include <algorithm>
#include <meta>
#include <utility>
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

int failures = 0;

consteval auto assert_eq(std::meta::token_sequence, std::meta::token_sequence args_)
    -> std::meta::token_sequence { auto parts_ = my_split_commas(args_); std::meta::token_sequence a = parts_[0]; std::meta::token_sequence b = parts_[1];
  return ^^{ do { if (!((\(a)) == (\(b)))) ++failures; } while (false) };
} consteval assert_eq!(...) = assert_eq; consteval assert_eq!(this auto&&, ...) = assert_eq;

// The form given in the milestone discussion, aborting on failure.
consteval auto assert_eq_abort(std::meta::token_sequence, std::meta::token_sequence args_)
    -> std::meta::token_sequence { auto parts_ = my_split_commas(args_); std::meta::token_sequence a = parts_[0]; std::meta::token_sequence b = parts_[1];
  return ^^{ do { if (!((\(a)) == (\(b)))) __builtin_abort(); } while (false) };
} consteval assert_eq_abort!(...) = assert_eq_abort;

constexpr int factorial(int n) { return n < 2 ? 1 : n * factorial(n - 1); }

int main() {
  int x = 5, y = 6;
  assert_eq_abort!(x + 1, y);

  assert_eq!(6, factorial(3));
  if (failures != 0) __builtin_abort();

  assert_eq!(42, factorial(3));
  if (failures != 1) __builtin_abort();

  // Commas nested in ( ), [ ] or { } do not split (the macro's own rule).
  x = 3;
  assert_eq!((std::pair<int, int>{1, 2}.second) + 1, x);
  assert_eq!(std::pair{1, 2}.second + 1, x);
  assert_eq!(std::max(1, 3), x);
  if (failures != 1) __builtin_abort();

  // `< >` does not nest: the comma in `std::pair<int, int>` would split, so
  // the caller wraps that piece in parentheses, in either position.
  assert_eq!((std::pair<int, int>{1, 2}.second + 1), x);
  assert_eq!(x, (std::pair<int, int>{1, 2}.second + 1));
  if (failures != 1) __builtin_abort();

  // Without the parentheses in the macro, `1 | 2 == 3` would compare first.
  assert_eq!(1 | 2, 3);
  if (failures != 1) __builtin_abort();

  // As the sole statement of an if with an else.
  if (failures == 1)
    assert_eq!(1, 2);
  else
    __builtin_abort();
  if (failures != 2) __builtin_abort();

  // The arguments are raw tokens: a lambda is fine.
  assert_eq!([] { return 1; }(), 1);
  if (failures != 2) __builtin_abort();

  // No evaluate-once guarantee: each operand runs as often as the expansion
  // mentions it (here once).
  int n = 0;
  assert_eq!(++n, 1);
  if (failures != 2 || n != 1) __builtin_abort();
}
