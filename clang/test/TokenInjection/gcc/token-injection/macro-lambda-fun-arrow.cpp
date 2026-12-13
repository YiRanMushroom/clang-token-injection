// Converted from gcc/testsuite/g++.dg/token-injection/macro-lambda-fun-arrow.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// P4380R1 §3.4, project form (raw-token macro) — fun!(p => p.x) and fun!((l, r) => l.y < r.y): a lambda macro that parses its own tokens
// Adapted from the paper: it computes {args, body} with a P2806 do expression
// and interpolates with `$tok` / `$args` / `$body`; here a consteval helper
// does the parsing and the interpolations are spelled `\(e)`.
// PROJECT DESIGN (milestones-r1.md, M4): `fun` is an ordinary consteval
// function, not a `__macro` declaration.

#include <algorithm>
#include <cstddef>
#include <meta>
#include <gtl/tokens>
#include <vector>

struct Fun {
    std::meta::token_sequence args;
    std::meta::token_sequence body;
};

consteval auto parse_fun(std::meta::token_sequence tokens) -> Fun {
    auto args = gtl::list_builder(^^{ , });
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        auto const tok = tokens[i];
        if (token_kind_of(tok) == std::meta::token_kind::identifier) {
            args += ^^{ auto&& \(tok) };
        } else if (tok == ^^{ = }) {
            if (tokens[i + 1] != ^^{ > }) {
                throw "expected '=>' token";
            }
            return Fun{
                .args = args,
                .body = tokens.subseq(i + 2),
            };
        }
    }
    throw "failed to parse fun";
}

consteval auto fun(std::meta::token_sequence, std::meta::token_sequence tokens) -> std::meta::token_sequence {
    auto [args, body] = parse_fun(tokens);
    return ^^{
        [&](\(args)) -> decltype(auto) {
            return \(body);
        }
    };
} consteval fun!(...) = fun;

struct Point { int x; int y; };

int main() {
  std::vector<Point> points = {{1, 2}, {3, 1}};

  // Everything between the brackets is one sequence, commas included.
  std::ranges::sort(points, fun!((l, r) => l.y < r.y));
  if (points[0].x != 3 || points[1].x != 1) __builtin_abort();
  if (fun!(a => (a, 5))(1) != 5) __builtin_abort();
  if (fun!(a => a, 5)(1) != 5) __builtin_abort();      // body is `a , 5`

  auto get_x = fun!(p => p.x);
  if (get_x(points[0]) != 3) __builtin_abort();

  // Captures by reference from the invocation scope.
  int base = 10;
  if (fun!(v => v + base)(5) != 15) __builtin_abort();

  // No parameters.
  if (fun!(() => 7)() != 7) __builtin_abort();
}
