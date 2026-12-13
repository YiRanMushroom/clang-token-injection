// Converted from gcc/testsuite/g++.dg/token-injection/macro-exit-lambda.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// P4380R1 §3.4, project form (raw-token macro) — M4 exit: λ!(_1.y < _2.y), an abbreviated lambda whose arity is read from its tokens
// PROJECT DESIGN (milestones-r1.md, M4): `λ` is an ordinary consteval
// function; its body is the paper's (the `__macro` declaration:
// not-planned/paper-macro-forms.C).  It walks the token sequence with the M2
// token API (range-for over tokens, token_kind_of, identifier_of).

#include <algorithm>
#include <meta>
#include <gtl/tokens>
#include <optional>
#include <string_view>
#include <vector>

consteval auto placeholder_index(std::string_view id) -> std::optional<int> {
    if (id.size() == 2 and id[0] == '_' and '1' <= id[1] and id[1] <= '9') {
        return id[1] - '0';
    }
    return std::nullopt;
}

consteval auto λ(std::meta::token_sequence, std::meta::token_sequence body) -> std::meta::token_sequence {
    auto arity = std::optional<int>();
    for (std::meta::token tok : body) {
        if (token_kind_of(tok) == std::meta::token_kind::identifier) {
            arity = std::max(arity, placeholder_index(identifier_of(tok)));
        }
    }

    auto params = gtl::list_builder(^^{ , });
    for (int i = 1; i <= arity.value_or(0); ++i) {
        params += ^^{ auto&& \(std::meta::id("_", i)) };
    }

    return ^^{ [&](\(params)) -> decltype(auto) { return \(body); } };
} consteval λ!(...) = λ;

struct Point {
    int x;
    int y;
    auto operator==(Point const&) const -> bool = default;
};

int main() {
  // The paper's use.
  std::vector<Point> points = {{1, 2}, {3, 1}};
  std::ranges::sort(points, λ!(_1.y < _2.y));
  if (points != std::vector<Point>{{3, 1}, {1, 2}}) __builtin_abort();

  // Arity is the highest placeholder mentioned, so _1 may go unused.
  if (λ!(_2)(1, 2) != 2) __builtin_abort();
  if (λ!(_1 + _2 + _3)(1, 2, 3) != 6) __builtin_abort();

  // No placeholder: a nullary lambda.
  if (λ!(7)() != 7) __builtin_abort();

  // Anaphoric, "necessarily unhygienic": other names bind at the invocation.
  int threshold = 1;
  int r[] = {-1, 2, 0, 5};
  if (std::ranges::count_if(r, λ!(_1 > threshold)) != 2) __builtin_abort();

  // Identifiers that merely look similar are not placeholders.
  int _0 = 40, _10 = 2;
  if (λ!(_0 + _10)() != 42) __builtin_abort();

  static_assert(λ!(_1 * 2)(21) == 42);

  // The compiler does not split: a top-level comma is part of the body.
  if (λ!((void)_1, _2)(1, 2) != 2) __builtin_abort();
}
