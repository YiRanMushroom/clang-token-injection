// Converted from gcc/testsuite/g++.dg/token-injection/macro-exit-vec.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// P4380R1 §3.9, project form (raw-token macro) — M4 exit: vec!{ a, b, }, a variable number of items split by the macro itself
// PROJECT DESIGN (milestones-r1.md, M4).  The paper's `vec` is
// `template <class... Args> __macro vec(Args&&... args)` with typed parameters
// and a P2806 do expression (not-planned/paper-macro-forms.C,
// not-planned/do-expr-macros.C).  Here the macro has the fixed signature
// (receiver, args): `args` is everything between the brackets, and the macro
// splits it at top-level commas with its own my_split_commas (the library
// version is M5).  The do expression is replaced by an immediately-invoked
// lambda; libc++'s `__emplace_back_assume_capacity` by `emplace_back`.
// A trailing comma gives an empty last piece, which this macro skips: the
// paper's "trailing comma with braces only" rule becomes the macro's choice.

#include <algorithm>
#include <concepts>
#include <memory>
#include <meta>
#include <type_traits>
#include <vector>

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

consteval auto vec(std::meta::token_sequence, std::meta::token_sequence args) -> std::meta::token_sequence {
    auto items = my_split_commas(args);
    if (items.back().empty()) items.pop_back();         // trailing comma, or no items at all
    if (items.empty()) throw "vec! needs at least one element";

    auto emplace_back_loop = std::meta::token_sequence();
    for (std::meta::token_sequence item : items) {
        emplace_back_loop += ^^{
            res.emplace_back(\(item));
        };
    }

    // The element type comes from the first item; decltype does not evaluate
    // it, so every item is evaluated exactly once below.  Raw tokens: the
    // lambda's `res` is visible to the items (unhygienic).
    return ^^{
        [&] {
            auto res = ::std::vector<::std::remove_cvref_t<decltype((\(items[0])))>>();
            res.reserve(\(std::meta::reflect_constant(items.size())));
            \(emplace_back_loop)
            return res;
        }()
    };
} consteval vec!(...) = vec;

int made = 0;
std::unique_ptr<int> make(int v) { ++made; return std::make_unique<int>(v); }

int main() {
  // The paper's use: move-only elements, brace form, trailing comma.
  auto v = vec!{
      std::make_unique<int>(1),
      std::make_unique<int>(2),
  };
  static_assert(std::same_as<decltype(v), std::vector<std::unique_ptr<int>>>);
  if (v.size() != 2 || *v[0] != 1 || *v[1] != 2) __builtin_abort();

  // The form in the milestone table.
  auto w = vec!(1, 2, 3);
  static_assert(std::same_as<decltype(w), std::vector<int>>);
  if (w.size() != 3 || w[2] != 3) __builtin_abort();

  // Each item is evaluated once, in order.
  auto u = vec![make(10), make(20), make(30)];
  if (made != 3 || *u[1] != 20) __builtin_abort();

  // One item; an item with a nested comma; an lvalue first item.
  int one = 7;
  auto s = vec!(one);
  static_assert(std::same_as<decltype(s), std::vector<int>>);
  auto t = vec!(std::max(1, 2), one);
  if (s.size() != 1 || t.size() != 2 || t[0] != 2) __builtin_abort();

  // The macro's splitting does not know `< >`: the caller parenthesizes.
  auto p = vec!((std::pair<int, int>(3, 4).second), 5);
  if (p.size() != 2 || p[0] != 4) __builtin_abort();
}
