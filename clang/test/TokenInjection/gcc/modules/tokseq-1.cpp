// Converted from gcc/testsuite/g++.dg/modules/tokseq-1_a.C, tokseq-1_b.C by dg2lit.py
// XFAIL: *
// clang: operator macros in function templates are T2-OPER-TMPL.
// clang: needs raw-token, receiver and operator macros, also in templates, across modules (T2-RECV, T2-OPER, T3-DEPMAC, T6-SEQ).
// REQUIRES: cxx-stdlib-run
// RUN: rm -rf %t
// RUN: split-file --leading-lines %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro --precompile -Xclang -verify %t/tokseq-1_a.cppm -o %t/tokseq.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -c %t/tokseq.pcm -o %t/tokseq.o
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro -fmodule-file=tokseq=%t/tokseq.pcm %t/tokseq-1_b.cpp %t/tokseq.o -o %t/tokseq-1_b.out
// RUN: %t/tokseq-1_b.out

//--- tokseq-1_a.cppm
// expected-no-diagnostics
//
// Token sequences and macro state of templates in a module interface
// (IMPLEMENTATION_NOTES, "Token sequences and macro state in modules").

module;
#include <meta>
export module tokseq;
// dg2lit: was { dg-module-cmi tokseq }

export using seq = std::meta::token_sequence;

// Token sequence constants in the CMI: plain tokens, entity and value
// tokens, a default member initializer.
export constexpr seq answer_tokens = ^^{ 6 * 7 };
export constexpr seq typed_tokens = ^^{ constexpr \(^^int) typed_var = \(std::meta::reflect_constant(40)) + 2; };
export struct holder { seq ts = ^^{ 1 + 2 }; };

// Literals in the bodies of exported consteval functions (macros).
export consteval seq answer(seq, seq) { return answer_tokens; }
export consteval seq plus1(seq, seq a) { return ^^{ (\(a)) + 1 }; }
export consteval seq from_holder(seq, seq) { return holder{}.ts; }
export consteval seq typed(seq, seq) { return typed_tokens; }

// Raw-token macros with a receiver.
export consteval seq getv(seq r, seq) { return ^^{ \(r).v }; }
export consteval seq decl(seq r, seq a) { return ^^{ int \(a) = \(r).v; }; }

// Waiting macro calls: a rest-of-block region, a call in a trailing
// return type, a call in a default member initializer.
export template <class T> constexpr int waiting(T t) { int k = 1; t.decl!(m); return k + m; }
export template <class T> constexpr auto vof(T t) -> decltype(t.getv!()) { return t.getv!() * 2; }
export template <class T> struct box { T t; int w = t.getv!() + 1; };

// Type-dependent operator expressions: operator sites and marks.
export template <class T> constexpr int twice_inc(T a) { int before = 10; int r = a++ * 2; return r + before; }
export template <class T> struct ops {
  static constexpr int run(T a) { int n = 0; for (int i = 0; i < 2; ++i) { n += a++ * 2; } return n; }
  T a;
  int dm = a++ * 2;	// no mark here: the expansion is one expression
};

// An operator macro of the module.
export struct W { int v; };
consteval seq inc_impl(seq r, seq) { return ^^{ \(r).v + 1 }; }
export consteval operator++(W, int) = inc_impl;

//--- tokseq-1_b.cpp
//
//

#include <meta>
import tokseq;

struct S { int v; };
// An operator macro of the importer, selected in the module's templates.
struct Z { int v; };
consteval seq zinc(seq r, seq) { return ^^{ \(r).v + 100 }; }
consteval operator++(Z, int) = zinc;

// Constants read from the CMI.
static_assert(answer_tokens == ^^{ 6 * 7 });
static_assert(answer_tokens.size() == 3);
static_assert(holder{}.ts == ^^{ 1 + 2 });
static_assert(answer!() == 42);
static_assert(plus1!(2) * 3 == 5);		// spliced: (2) + 1 * 3
static_assert(from_holder!() * 2 == 5);
typed!();
static_assert(typed_var == 42);

// Waiting calls of the module's templates.
static_assert(waiting(S{4}) == 5);
static_assert(vof(S{7}) == 14);
static_assert(box<S>{S{3}}.w == 4);

// Operator sites: no macro, a macro of the module, a macro of the
// importer.  With the mark the statement is parsed again: a.v + 1 * 2.
static_assert(twice_inc(5) == 20);
static_assert(twice_inc(W{5}) == 5 + 1 * 2 + 10);
static_assert(twice_inc(Z{5}) == 5 + 100 * 2 + 10);
static_assert(ops<int>::run(1) == 2 * 1 + 2 * 2);
static_assert(ops<W>::run(W{5}) == 2 * (5 + 1 * 2));
// A default member initializer has no mark: one expression.
static_assert(ops<W>{W{5}}.dm == (5 + 1) * 2);

int
main ()
{
  S s{4};
  if (waiting(s) != 5 || vof(s) != 8 || box<S>{s}.w != 5)
    __builtin_abort ();
  W w{5};
  Z z{5};
  if (twice_inc(w) != 17 || twice_inc(z) != 215 || twice_inc(5) != 20)
    __builtin_abort ();
}
