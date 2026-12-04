// Converted from gcc/testsuite/g++.dg/token-injection/interp-pack-sep.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2 — pack interpolation with a separator: \(e...; sep), where sep is anything \( ) takes
// "This is occasionally helpful as a more compile-time efficient way of doing
// concatenation."  The only example is in §3.9.

#include <meta>

using std::meta::token_sequence;

// A token sequence as separator.
template <int... Is>
consteval token_sequence sum() { return ^^{ \(std::meta::reflect_constant(Is)...; ^^{ + }) }; }
static_assert(sum<1, 2, 3>() == ^^{ \(std::meta::reflect_constant(1)) + \(std::meta::reflect_constant(2)) + \(std::meta::reflect_constant(3)) });
static_assert(sum<1>() == ^^{ \(std::meta::reflect_constant(1)) });                 // one element: no separator
static_assert(sum<>().empty());                        // empty pack: nothing

// The separator may be several tokens.
consteval token_sequence chain(auto... pieces) { return ^^{ \(pieces...; ^^{ ) and ( }) }; }
static_assert(chain(^^{ a }, ^^{ b }, ^^{ c }) == ^^{ a ) and ( b ) and ( c });

// The empty sequence as separator: plain concatenation.  This is the §3.9
// "Pack Expansion" column, without the macro around it:
//     \( ^^{ res.__emplace_back_assume_capacity(\(args)); }...; ^^{ } )
template <int... Is>
consteval token_sequence emplace_all() {
  auto emplace_back_loop = ^^{
      \(
          ^^{
              res.emplace_back(\(std::meta::reflect_constant(Is)));
          }...;
          ^^{ }
      )
  };
  return emplace_back_loop;
}
static_assert(emplace_all<1, 2>() == ^^{ res.emplace_back(\(std::meta::reflect_constant(1))); res.emplace_back(\(std::meta::reflect_constant(2))); });
static_assert(emplace_all<>().empty());

// It gives the same tokens as the "Simple Loop" column.
template <int... Is>
consteval token_sequence emplace_loop() {
  auto emplace_back_loop = std::meta::token_sequence();
  for (int v : {Is...}) {
    emplace_back_loop += ^^{ res.emplace_back(\(std::meta::reflect_constant(v))); };
  }
  return emplace_back_loop;
}
static_assert(emplace_all<4, 5, 6>() == emplace_loop<4, 5, 6>());

// "sep must be any interpolable value": the separator goes through the same
// type dispatch as any interpolation.
template <int... Is>
consteval token_sequence with_operator() { return ^^{ \(std::meta::reflect_constant(Is)...; std::meta::operators::op_pipe) }; }
static_assert(with_operator<1, 2>() == ^^{ \(std::meta::reflect_constant(1)) | \(std::meta::reflect_constant(2)) });

template <int... Is>
consteval token_sequence with_punctuator() { return ^^{ \(std::meta::reflect_constant(Is)...; std::meta::punctuator::colon_colon) }; }
static_assert(with_punctuator<1, 2>() == ^^{ \(std::meta::reflect_constant(1)) :: \(std::meta::reflect_constant(2)) });

consteval token_sequence with_token(auto... pieces) { return ^^{ \(pieces...; std::meta::id("then")) }; }
static_assert(with_token(^^{ a }, ^^{ b }) == ^^{ a then b });

consteval token_sequence with_entity(auto... pieces) { return ^^{ \(pieces...; ^^int) }; }
static_assert(with_entity(^^{ a }, ^^{ b }) == ^^{ a \(^^int) b });

consteval token_sequence with_value(auto... pieces) { return ^^{ \(pieces...; std::meta::reflect_constant(0)) }; }
static_assert(with_value(^^{ a }, ^^{ b }) == ^^{ a \(std::meta::reflect_constant(0)) b });

// The separator is evaluated with the enclosing literal and may depend on
// local state; a list_builder converts and is accepted too.
consteval token_sequence with_local_sep(bool semi, auto... pieces) {
  token_sequence sep = semi ? ^^{ ; } : ^^{ , };
  return ^^{ \(pieces...; sep) };
}
static_assert(with_local_sep(true, ^^{ a }, ^^{ b }) == ^^{ a ; b });
static_assert(with_local_sep(false, ^^{ a }, ^^{ b }) == ^^{ a , b });

// Default separator is the comma: `\(e...)` is `\(e...; ^^{ , })`.
consteval bool default_is_comma(auto... pieces) {
  return ^^{ \(pieces...) } == ^^{ \(pieces...; ^^{ , }) };
}
static_assert(default_is_comma(^^{ a }, ^^{ b }, ^^{ c }));

// DECIDED (see IMPLEMENTATION_NOTES.md): the `;` inside an interpolation — `\(e...; sep)` is the
// only place an interpolation contains `;`.  Not stated: whether the pattern
// before `...` may be a comma expression or contain a lambda with `;` inside
// (implemented: it is an ordinary expression, `;` at nesting depth 0 after `...`
// starts the separator), and how often `sep` is evaluated (implemented: once per
// evaluation of the literal, not once per gap).
consteval token_sequence counts_evaluations(auto... pieces) {
  int n = 0;
  auto r = ^^{ \(pieces...; (++n, ^^{ / })) };
  return n == 1 ? r : ^^{ evaluated more than once };
}
static_assert(counts_evaluations(^^{ a }, ^^{ b }, ^^{ c }) == ^^{ a / b / c });
