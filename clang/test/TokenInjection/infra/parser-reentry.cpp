// Parsing injected tokens in the middle of the parse of something else: the
// outer parser state the nested parse must neither see nor disturb (inside a
// template argument list, during a tentative parse that backtracks, inside a
// class body, inside an expression).

// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// expected-no-diagnostics

template <int N> struct Arr {
  using type = int;
  static constexpr int value = N;
};

// Inside a template argument list, where '>' ends the list in the outer
// parse but is an operator in the injected tokens.
Arr<__builtin_ti_test_parse_decls("constexpr bool gt = 2 > 1;")> a1;
static_assert(gt);
static_assert(Arr<__builtin_ti_test_parse_expr("3 > 2 ? 5 : 6")>::value == 5);

// During a tentative parse (function declarator or variable with a
// parenthesized initializer): the template-id is annotated while the
// preprocessor backtracks, so the injected tokens must not enter its cache.
int t1(Arr<__builtin_ti_test_parse_decls(
    "constexpr int g9 = 9; constexpr int h9 = g9 + 1;")>::type(1));
static_assert(h9 == 10);
int t2(Arr<__builtin_ti_test_parse_expr("h9 * 2")>::type(t1));
static_assert(sizeof(Arr<__builtin_ti_test_parse_expr("g9 + h9")>) == 1);
static_assert(Arr<__builtin_ti_test_parse_expr("g9 + h9")>::value == 19);

// Inside a class body that is itself inside a namespace, with an injection
// that declares a class.
namespace ns {
struct K {
  int m[__builtin_ti_test_parse_expr("sizeof(int)")];
  static_assert(__builtin_ti_test_parse_decls("struct Inj { int x, y; };"));
  static_assert(__builtin_ti_test_parse_members(
      (K *)0, "struct Member { Inj i; }; Member mem;"));
  int after;
};
} // namespace ns
static_assert(sizeof(ns::K) == sizeof(int) * 5 + sizeof(ns::Inj));

// Inside parentheses, brackets and a braced initializer of the outer parse.
constexpr int arr[] = {1, (__builtin_ti_test_parse_expr("(2)")), 3};
static_assert(arr[__builtin_ti_test_parse_expr("[]{ return 1; }()")] == 2);

// The statement form inside an expression of a statement. (The constant
// evaluators accept a statement expression only if its last statement is an
// expression statement.)
constexpr int stmt_in_expr() {
  int r = 1;
  int s = (__builtin_ti_test_parse_stmts("r += 1; { int t = r * 10; r = t; } r += 0;"),
           r + 1);
  return s;
}
static_assert(stmt_in_expr() == 21);
