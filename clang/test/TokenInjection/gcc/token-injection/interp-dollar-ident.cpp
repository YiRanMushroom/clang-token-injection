// Converted from gcc/testsuite/g++.dg/token-injection/interp-dollar-ident.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §4.2 — $e without braces interpolates a single identifier expression; the interpolation ends where the identifier ends
// "$e is also allowed in the case where you just want to interpolate an
// identifier (the typical case)."

#include <meta>

constexpr std::meta::info n = std::meta::reflect_constant(3);
constexpr std::meta::token_sequence seq = ^^{ a b };
constexpr std::meta::info ty = ^^int;
constexpr std::meta::operators op = std::meta::operators::op_pipe;
constexpr std::meta::token tok = std::meta::id("name");

// Equivalent to ${e} and \(e) for each dispatch case.
static_assert(^^{ x $n } == ^^{ x \(n) });
static_assert(^^{ x $n } == ^^{ x ${n} });
static_assert(^^{ [ $seq ] } == ^^{ [ a b ] });
static_assert(^^{ $ty v; } == ^^{ \(ty) v; });
static_assert(^^{ l $op r } == ^^{ l | r });
static_assert(^^{ auto&& $tok } == ^^{ auto&& name });

// The interpolated expression is exactly one identifier.  Whatever follows
// is ordinary tokens of the literal.
static_assert(^^{ $ty& } == ^^{ \(ty) & });                      // §2.10 writes ${ty}& ; both work
static_assert(^^{ $ty& } == ^^{ ${ty}& });
static_assert(^^{ $ty(~+e) } == ^^{ \(ty) ( ~ + e ) });          // §2.10: `$ty(~+e)`
static_assert(^^{ operator $op($ty lhs, $ty rhs) }
           == ^^{ operator \(op) ( \(ty) lhs , \(ty) rhs ) });   // §2.10: `$op(` is not a call of op
static_assert(^^{ $seq.size() } == ^^{ a b . size ( ) });        // not \(seq.size())
static_assert(^^{ $seq[0] } == ^^{ a b [ 0 ] });                 // not \(seq[0])
static_assert(^^{ $n+1 } == ^^{ \(n) + 1 });
static_assert(^^{ [&]($seq) } == ^^{ [&](a b) });                // §3.4: `[&]($args)`
static_assert(^^{ return $seq; } == ^^{ return a b; });          // §3.4: `return $body;`

// To interpolate more than an identifier, use braces.
static_assert(^^{ ${std::meta::reflect_constant(seq.size())} } == ^^{ \(std::meta::reflect_constant(seq.size())) });
static_assert(^^{ ${seq[0]} } == ^^{ a });

// The identifier is the longest one the lexer finds: `$nx` names `nx`, not
// `n` followed by `x`.
constexpr std::meta::info nx = std::meta::reflect_constant(7);
static_assert(^^{ $nx } == ^^{ \(nx) });
static_assert(^^{ $n x } == ^^{ \(n) x });

// Adjacent interpolations do not paste.  (`$tok$tok` is one identifier token
// to GCC; it is split at each `$`.)
static_assert(^^{ $tok$tok } == ^^{ name name });
static_assert(^^{ $n$nx$n }.size() == 3);

// The identifier is looked up where the literal is written, like any
// interpolated expression.
consteval std::meta::token_sequence local(int k) {
  auto name = std::meta::id("v", k);
  return ^^{ int $name = \(std::meta::reflect_constant(k)); };
}
static_assert(local(2) == ^^{ int v2 = \(std::meta::reflect_constant(2)); });

constexpr auto bad = ^^{ $no_such_name };   // expected-error {{}}

// `$` followed by a qualified name — "just an identifier" is all §4.2 says.
// `$a::b` interpolates `a` alone, which here is a namespace and therefore not
// an expression.
namespace ns { constexpr int value = 1; }
constexpr auto qualified = ^^{ $ns::value };   // expected-error {{}}
static_assert(^^{ ${std::meta::reflect_constant(ns::value)} } == ^^{ \(std::meta::reflect_constant(1)) });

// `$` followed by a digit — §3.4 suggests `$1` / `$0` as lambda placeholders
// "if you really like Swift".  `$1` is one identifier token to GCC, so inside
// a literal it is the interpolation of the name `1`, which is an error; the
// placeholder is written `\$1`.
constexpr auto digit = ^^{ $1 };               // expected-error {{}}
