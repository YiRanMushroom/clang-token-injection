// Converted from gcc/testsuite/g++.dg/token-injection/macro-signature.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// M4: a macro is anything callable with two arguments
// (token_sequence receiver, token_sequence args), selected by ordinary
// overload resolution.  DECIDED (user, 2026-12-01): further parameters with
// default arguments are allowed; the default arguments are evaluated at the
// expansion, so `info where = macro_expansion_context()` as a parameter is
// the same as calling it in the body.

#include <meta>
#include <gtl/tokens>
#include <string_view>
using namespace std::literals;
using seq = std::meta::token_sequence;

// Spelling 1: the context is asked for in the body.
consteval seq where_body(seq, seq)
{
  std::meta::info where = std::meta::macro_expansion_context();
  return ^^{ \(std::meta::str_lit(identifier_of(where))) };
}

// Spelling 2: the context is a defaulted third parameter.
consteval seq where_param(seq, seq,
			  std::meta::info where = std::meta::macro_expansion_context())
{
  return ^^{ \(std::meta::str_lit(identifier_of(where))) };
}

// Both in one macro: they agree.
consteval seq where_same(seq, seq,
			 std::meta::info where = std::meta::macro_expansion_context())
{
  return ^^{ \(std::meta::reflect_constant(where == std::meta::macro_expansion_context())) };
}

namespace N {
  constexpr std::string_view a = where_body!();
  constexpr std::string_view b = where_param!();
  static_assert(a == "N"sv && b == "N"sv);
  static_assert(where_same!());

  struct S {
    static constexpr std::string_view a = where_body!();
    static constexpr std::string_view b = where_param!();
    static_assert(where_same!());
  };
  static_assert(S::a == "S"sv && S::b == "S"sv);

  constexpr bool fn()
  {
    return where_body!() == "fn"sv && where_param!() == "fn"sv && where_same!();
  }
  static_assert(fn());
}

// Other defaulted parameters, by-reference parameters, templates, and
// overloads: ordinary overload resolution with two token_sequence arguments.
consteval seq with_int(seq, seq args, int k = 40) { return ^^{ (\(args) + \(std::meta::reflect_constant(k))) }; }
consteval seq by_ref(const seq &, const seq &args) { return args; }
template<class T> consteval seq tmpl(T, T args) { return args; }
consteval seq over(int) { return ^^{ 0 }; }
consteval seq over(seq, seq) { return ^^{ 2 }; }
consteval seq over(seq, seq, seq) { return ^^{ 3 }; }
consteval seq variadic(auto... a) { return ^^{ \(std::meta::reflect_constant(sizeof...(a))) }; }

static_assert(with_int!(2) == 42);
static_assert(by_ref!(7) == 7);
static_assert(tmpl!(8) == 8);
static_assert(over!() == 2);
static_assert(variadic!() == 2);

// The result converts to token_sequence like the operand of a return.
consteval gtl::list_builder<> built(seq, seq args)
{
  gtl::list_builder<> b;
  b += args;
  b += ^^{ 5 };
  return b;
}
static_assert((built!(1, 2 +)) == 7);

int main()
{
  if (where_body!() != "main"sv || where_param!() != "main"sv)
    __builtin_abort();
}
