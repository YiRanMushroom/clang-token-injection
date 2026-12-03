// Converted from gcc/testsuite/g++.dg/token-injection/dollar-paper-forms.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §4.2 — the paper's uses of the $ spelling (§2.10 bitmask operators, §3.4 fun, §3.11 defer) as token-value checks
// No injection and no macros here: each shape is built as a value and
// compared with the same shape written with \(e).  The injected / macro
// forms in \(e) spelling are m9/exit-bitmask.C, m4/lambda-fun-arrow.C and
// m4/exit-defer.C.

#include <meta>

namespace N { enum class Permission { None = 0, Read = 1, Write = 2 }; }

// --- §2.10: the unary operators, as written.
consteval std::meta::token_sequence unary_dollar(std::meta::info ty) {
  return ^^{
    constexpr auto operator+($ty e) {
        return std::to_underlying(e);
    }

    constexpr auto operator~($ty e) -> $ty {
        return $ty(~+e);
    }
  };
}
consteval std::meta::token_sequence unary_backslash(std::meta::info ty) {
  return ^^{
    constexpr auto operator+(\(ty) e) {
        return std::to_underlying(e);
    }

    constexpr auto operator~(\(ty) e) -> \(ty) {
        return \(ty)(~+e);
    }
  };
}
static_assert(unary_dollar(^^N::Permission) == unary_backslash(^^N::Permission));

// --- §2.10: the `binary` lambda, as written (the lambda captures ty by
// copy; the interpolations name the captured ty and the parameters).
consteval std::meta::token_sequence binary_dollar(std::meta::info ty,
                                                  std::meta::operators o,
                                                  std::meta::operators o_eq) {
  auto binary = [=](std::meta::operators op, std::meta::operators op_eq) {
    return ^^{
      constexpr auto operator $op($ty lhs, $ty rhs) -> $ty {
          return $ty(+lhs $op +rhs);
      }

      constexpr auto operator $op_eq(${ty}& lhs, $ty rhs) -> ${ty}& {
          lhs = lhs $op rhs;
          return lhs;
      }
    };
  };
  return binary(o, o_eq);
}
consteval std::meta::token_sequence binary_backslash(std::meta::info ty,
                                                     std::meta::operators op,
                                                     std::meta::operators op_eq) {
  return ^^{
    constexpr auto operator \(op)(\(ty) lhs, \(ty) rhs) -> \(ty) {
        return \(ty)(+lhs \(op) +rhs);
    }

    constexpr auto operator \(op_eq)(\(ty)& lhs, \(ty) rhs) -> \(ty)& {
        lhs = lhs \(op) rhs;
        return lhs;
    }
  };
}
using enum std::meta::operators;
static_assert(binary_dollar(^^N::Permission, op_pipe, op_pipe_equals)
           == binary_backslash(^^N::Permission, op_pipe, op_pipe_equals));
static_assert(binary_dollar(^^N::Permission, op_ampersand, op_ampersand_equals)
           != binary_dollar(^^N::Permission, op_caret, op_caret_equals));

// `$op_eq` is the identifier op_eq, not `$op` followed by `_eq`.
static_assert(binary_dollar(^^N::Permission, op_pipe, op_pipe_equals).size()
           == binary_backslash(^^N::Permission, op_pipe, op_pipe_equals).size());

// With op_pipe the operator name is `operator |`: two tokens.
consteval bool op_token_is_pipe() {
  auto ts = binary_dollar(^^N::Permission, op_pipe, op_pipe_equals);
  return ts[3] == ^^{ | };      // constexpr auto operator |
}
static_assert(op_token_is_pipe());

// --- §3.4 `fun`: `auto&& $tok` with tok a std::meta::token, then
// `[&]($args) -> decltype(auto) { return $body; }`.
consteval std::meta::token_sequence fun_shape(std::meta::token_sequence tokens) {
  auto args = std::meta::list_builder(^^{ , });
  std::meta::token_sequence body;
  for (std::size_t i = 0; i < tokens.size(); ++i) {
    auto const tok = tokens[i];
    if (token_kind_of(tok) == std::meta::token_kind::identifier) {
      args += ^^{ auto&& $tok };
    } else if (tok == ^^{ = }) {
      body = tokens.subseq(i + 2);
      break;
    }
  }
  return ^^{
    [&]($args) -> decltype(auto) {
        return $body;
    }
  };
}
static_assert(fun_shape(^^{ p => p.x })
           == ^^{ [&](auto&& p) -> decltype(auto) { return p.x; } });
static_assert(fun_shape(^^{ (l, r) => l.y < r.y })
           == ^^{ [&](auto&& l, auto&& r) -> decltype(auto) { return l.y < r.y; } });

// `$args` interpolates a list_builder (convertible to token_sequence:
// dispatch case 1), exactly as `\(args)` does.
consteval bool list_builder_dollar() {
  auto args = std::meta::list_builder(^^{ , });
  args += ^^{ a };
  args += ^^{ b };
  return ^^{ ($args) } == ^^{ (\(args)) } && ^^{ ($args) } == ^^{ (a, b) };
}
static_assert(list_builder_dollar());

// --- §3.11 `defer`: `auto _ = scope_guard([&]{ $body; });`
consteval std::meta::token_sequence defer_shape(std::meta::token_sequence body) {
  return ^^{
    auto _ = scope_guard([&]{ $body; });
  };
}
static_assert(defer_shape(^^{ std::println("deferred"); })
           == ^^{ auto _ = scope_guard([&]{ std::println("deferred"); ; }); });
static_assert(defer_shape(^^{ }) == ^^{ auto _ = scope_guard([&]{ ; }); });

// --- §3.4: the placeholders of λ "could just as easily be $1.  Or, if you
// really like Swift, $0."
// DECIDED (see IMPLEMENTATION_NOTES.md): is `$` special in macro argument tokens, or only inside
// `^^{ }`?  §4.2 says "inside of a token sequence"; a macro argument bound
// to a token_sequence parameter is not written inside a literal.  If it is
// not special there, `λ!($1.y < $2.y)` passes the identifiers `$1`, `$2`
// (valid GCC identifiers) and the macro can recognise them with
// identifier_of; if it is, the argument would have to be written
// `λ!(\$1.y < \$2.y)`.  Implemented: only inside `^^{ }`.  No macros in M2, so
// only the value side is checked here: an identifier token spelled `$1` can
// be made and recognised.
static_assert(identifier_of(^^{ \$1 }[0]) == "$1");
static_assert(identifier_of(std::meta::id("$", 1)) == "$1");
