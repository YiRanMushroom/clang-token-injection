// Sema asks the parser to parse namespace-scope declarations, member
// declarations and expressions (sema::TokenInjectionHandler), driven by
// __builtin_ti_test_parse_decls, __builtin_ti_test_parse_members and
// __builtin_ti_test_parse_expr.

// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify %s

// Namespace-scope declarations, at namespace scope.
static_assert(__builtin_ti_test_parse_decls(
    "constexpr int g1 = 1; namespace n1 { constexpr int v = 2; }"
    "template <class T> constexpr int tv = sizeof(T);"));
static_assert(g1 == 1 && n1::v == 2 && tv<char> == 1);

namespace outer {
static_assert(__builtin_ti_test_parse_decls("constexpr int in_outer = 3;"));
}
static_assert(outer::in_outer == 3);

// From a function body: the declarations go to the enclosing namespace, and
// the locals of the function are not visible to them.
constexpr int qglob = 1;
void from_function() {
  constexpr int qglob = 2;
  (void)qglob;
  (void)__builtin_ti_test_parse_decls("constexpr int seen = qglob;");
}
static_assert(seen == 1);

// From a class body: the declarations are not members, and a class they
// declare is not nested.
struct InClass {
  static_assert(__builtin_ti_test_parse_decls(
      "struct NotNested { int m; }; constexpr int from_class = 5;"));
};
static_assert(from_class == 5 && sizeof(NotNested) == sizeof(int));

// Member declarations into the class being parsed: fields keep their order,
// member function bodies and default member initializers are parsed at the
// end of the class, where they see all members.
struct S {
  int a;
  static_assert(__builtin_ti_test_parse_members(
      (S *)0, "int b; constexpr int get() const { return a + b + c + d; }"
              "int d = c * 10; static constexpr int k = 4;"));
  int c;
};
static_assert(sizeof(S) == 4 * sizeof(int));
static_assert(S::k == 4);
constexpr int use_s() {
  S s{1, 2, 30, 3}; // a, b, d, c: the injected fields come where they were injected
  return s.get();
}
static_assert(use_s() == 36);

// The access of a class starts private.
class C {
  static_assert(__builtin_ti_test_parse_members((C *)0, "int hidden;")); // #hidden
public:
  static_assert(__builtin_ti_test_parse_members((C *)0, "int also_hidden;")); // #also_hidden
  int shown;
};
int access(C &c) {
  return c.shown + c.hidden + c.also_hidden;
  // expected-error@-1 {{'hidden' is a private member of 'C'}}
  // expected-note@#hidden {{implicitly declared private here}}
  // expected-error@-3 {{'also_hidden' is a private member of 'C'}}
  // expected-note@#also_hidden {{declared private here}}
}

// Not into an outer class of the class being parsed.
struct Outer {
  struct Nested {
    static_assert(!__builtin_ti_test_parse_members((Outer *)0, "int x;")); // expected-error {{cannot inject members into 'Outer' while the definition of the nested class 'Nested' is being parsed}}
  };
};

// Errors in member declarations are reported at the token. (A default member
// initializer is parsed at the end of the class, after the hook returned.)
struct E {
  static_assert(!__builtin_ti_test_parse_members((E *)0, "int x y; int z;")); // expected-error {{expected ';' at end of declaration list}}
};

// A closing brace in the tokens does not end the class; the rest of the
// tokens is skipped.
struct E2 {
  static_assert(!__builtin_ti_test_parse_members((E2 *)0, "int x; } int y;")); // expected-error {{injected tokens close the class definition in which they are injected}}
  int z;
};
static_assert(sizeof(E2) == 2 * sizeof(int));

// Expressions, at namespace scope and in a function.
constexpr int ce = 7;
static_assert(__builtin_ti_test_parse_expr("ce * 2") == 14);
constexpr int in_function(int a) {
  int b = 1;
  return __builtin_ti_test_parse_expr("a + b + ce");
}
static_assert(in_function(2) == 10);
static_assert(__builtin_ti_test_parse_expr("1 2") == 1); // expected-error {{extra tokens after the injected expression}}
