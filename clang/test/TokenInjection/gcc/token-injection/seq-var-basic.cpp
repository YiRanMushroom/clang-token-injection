// Converted from gcc/testsuite/g++.dg/token-injection/seq-var-basic.C by dg2lit.py
// XFAIL: *
// clang: needs name! expansion of token sequence variables (T2-CALL).
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// Project design (user decision 2026-12-01): `name!` with a token sequence variable expands to its tokens
//
// If `name` (possibly qualified) names a constant variable of type
// std::meta::token_sequence, `name!` is replaced by the tokens of its
// value, like a macro without parameters.  No bracket is needed.
//   member-declaration, namespace-scope declaration: the tokens are
//       member-declarations / declarations;
//   start of a statement: statements, unless the token after `!` continues
//       an expression (the M7 list: . -> ( [ = += ... , << >> / % ^ | || <
//       > <= >= == != <=> ?), then it is an expression;
//   in an expression: the tokens are ONE expression, which what follows
//       continues: `callee!(1)` is a call, `two! * 3` multiplies the value
//       of the whole sequence.
// A ';' after `name!` in statement or declaration position is part of the
// expansion, as for M4 macros.

#include <meta>

using seq = std::meta::token_sequence;

// Member-declaration position.
constexpr auto getter = ^^{ constexpr int get() const { return x; } };
constexpr auto two_members = ^^{ int a = 1; int b = 2; };
struct P {
  int x;
  getter!
};
struct Q {
  two_members!
  int x = 5;
  getter!;
};
static_assert(P{3}.get() == 3 and Q{}.get() == 5 and Q{}.a + Q{}.b == 3);

// Namespace scope.
constexpr auto decls = ^^{ int from_decls = 11; constexpr int twelve = 12; };
decls!
static_assert(twelve == 12);
namespace ns {
  constexpr seq fn = ^^{ constexpr int f(int v) { return v + 1; } };
  fn!;
  constexpr auto value = ^^{ (40 + 2) };
}
static_assert(ns::f(1) == 2);

// Expression position.
constexpr auto two = ^^{ (1 + 1) };
constexpr auto sum = ^^{ 1 + 1 };
int y = two! * 3;
static_assert(two! * 3 == 6);
static_assert(sum! * 3 == 4);                   // spliced: 1 + 1 * 3
static_assert(ns::value! == 42 and ::ns::value! == 42 and ::two! == 2);
static_assert(two! + two! == 4 and -two! == -2 and (two!) == 2);
static_assert(two! != 3 and two != seq());      // `!=` is one token: an ordinary comparison of the variable
// What follows continues the expression.
constexpr int f(int v) { return v * 10; }
constexpr auto callee = ^^{ f };
static_assert(callee!(1) == 10);                // f(1)
constexpr int arr[3] = {5, 6, 7};
constexpr auto array = ^^{ arr };
static_assert(array![1] == 6);
struct S { int m; constexpr int twice() const { return 2 * m; } };
constexpr S s{21};
constexpr auto object = ^^{ s };
static_assert(object!.m == 21 and object!.twice() == 42);
// Template arguments, initializers.
template <int N> struct Num { static constexpr int value = N; };
static_assert(Num<two!>::value == 2);
constexpr int init[] = { two!, sum!, callee!(two!) };
static_assert(init[2] == 20);

// Static data members, also by qualified name.
struct Holder {
  static constexpr auto piece = ^^{ 7 };
  static constexpr int v = piece!;
  constexpr int get() const { return piece! + 1; }
};
static_assert(Holder::piece! == 7 and Holder::v == 7 and Holder{}.get() == 8);

// Built by a function.
consteval auto make_field(int n) -> seq {
  return ^^{ int \(std::meta::id("field_", n)) = \(n); };
}
constexpr auto fields = make_field(1) + make_field(2);
struct Fields { fields! };
static_assert(Fields{}.field_1 + Fields{}.field_2 == 3);

// Statement position.
int counter = 0;
constexpr auto bump = ^^{ ++counter; ++counter; };
constexpr auto bump_expr = ^^{ counter };
constexpr auto local_decl = ^^{ int local = 100; };

// In a template: a sequence that does not depend on the template.
template <class T>
constexpr T in_template(T t) {
  constexpr auto inner = ^^{ 1 };
  return t * two! + inner! + ns::value!;
}
static_assert(in_template(1L) == 45);

int main() {
  bump!
  bump!;
  if (counter != 4) __builtin_abort();
  bump_expr! = 10;                              // `=` continues an expression: counter = 10
  if (counter != 10) __builtin_abort();
  local_decl!
  if (local != 100) __builtin_abort();
  // A local constexpr variable.
  constexpr auto more = ^^{ counter += 5; };
  more!
  if (counter != 15 or y != 6 or from_decls != 11) __builtin_abort();
  if (true)
    bump!
  if (counter != 17) __builtin_abort();
}
