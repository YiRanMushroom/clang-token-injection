// Edits of a class template specialization while it is being instantiated
// (sema::OpenClass, LatePartsMode::AtCompletion): injected fields are laid
// out with the others, the late-parsed parts of injected members are parsed
// after the specialization's completion, and members are removed and bases
// added through the same entry points as for a parsed class. Driven by
// __builtin_ti_test_parse_members, __builtin_ti_test_add_member and
// __builtin_ti_test_generic3 in the member specification of a class
// template; a call that depends on the template is checked, and so edits
// the specialization, during the instantiation.

// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify %s

#define INJECT(C, S) static_assert(__builtin_ti_test_parse_members((C *)0, S))

// Injected fields keep their place among the fields of the pattern; member
// function bodies and default member initializers are parsed after the
// completion, where they see the complete class and the members declared
// after the injection.
template <class T> struct W1 {
  int a;
  INJECT(W1, "int b; constexpr int get() const { return a + b + c + sizeof(W1); }"
             "int d = k + sizeof(W1);");
  int c;
  static constexpr int k = 100;
};
static_assert(sizeof(W1<int>) == 4 * sizeof(int));
constexpr int use_w1() {
  W1<int> w{1, 2, 30, 3}; // a, b, d, c
  return w.get();
}
static_assert(use_w1() == 1 + 2 + 3 + 4 * sizeof(int));
static_assert(W1<int>{1, 2}.d == 100 + 4 * sizeof(int));
static_assert(W1<int>{1, 2, 3, 5}.d == 3);

// An injected anonymous union and a nested class with a field and a default
// member initializer.
template <class T> struct W2 {
  INJECT(W2, "union { int u1; char u2; };"
             "struct N { int n = sizeof(W2); }; N nested;");
};
static_assert(sizeof(W2<int>) == 2 * sizeof(int));
static_assert(W2<int>{}.nested.n == 2 * sizeof(int));

// ActOnFields checks the injected fields (they are in the list it lays out).
template <class T> struct W3 {
  INJECT(W3, "int flex[];"); // expected-error {{flexible array member 'flex' with type 'int[]' is not at the end of struct}}
  int after; // expected-note {{next field declaration is here}}
};
W3<int> w3; // expected-note {{in instantiation of template class 'W3<int>' requested here}}

// A default member initializer of an injected field that is needed before
// it is parsed (here by a default argument, parsed first) is diagnosed as in
// a parsed class.
template <class T> struct W4 { // expected-error {{default member initializer for 'm' needed within definition of enclosing class 'W4<int>' outside of member functions}}
  INJECT(W4, "int m = 1; void f(W4 = W4()) {}"); // expected-note {{default member initializer declared here}} \
                                                 // expected-note {{in evaluation of exception specification for 'W4<int>::W4' needed here}}
};
W4<int> w4; // expected-note {{in instantiation of template class 'W4<int>' requested here}}
struct P4 { // expected-error {{default member initializer for 'm' needed within definition of enclosing class 'P4' outside of member functions}}
  int m = 1; // expected-note {{default member initializer declared here}}
  void f(P4 = P4()) {} // expected-note {{in evaluation of exception specification for 'P4::P4' needed here}}
};

// Instantiated inside the body of a class being parsed, with an injected
// virtual function whose exception specification is parsed late.
struct VBase {
  virtual void g() noexcept;
};
template <class T> struct W5 : VBase {
  INJECT(W5, "void g() noexcept(sizeof(W5) > 0) override {} int k = sizeof(W5);");
};
struct Outer5 {
  W5<long> w;
  int after = w.k;
};
static_assert(W5<long>().k == sizeof(W5<long>));
static_assert(noexcept(W5<long>().g()));

// Removal of a member of a specialization, and an added base.
template <class T> struct W6 {
  int x;
  int y;
  static_assert(__builtin_ti_test_generic3(T(), "x"));
};
static_assert(sizeof(W6<int>) == sizeof(int));
static_assert(W6<int>{5}.y == 5);

struct B7 {
  int b = 7;
};
template <class T> struct W7 {
  static_assert(__builtin_ti_test_generic3(1, (T *)0));
};
static_assert(__is_base_of(B7, W7<B7>) && W7<B7>{}.b == 7);

// Members added by an evaluation during the instantiation; the undo of
// members added by a failed evaluation (here in a SFINAE context, without a
// diagnostic) removes them from the specialization, and their late-parsed
// parts are not parsed.
template <class C> consteval int add_then_fail() {
  __builtin_ti_test_add_member(
      (C *)0, "int extra; int f() { return undeclared_in_undone_body; }");
  int *p = nullptr;
  return *p;
}
template <class C> consteval int add() {
  return __builtin_ti_test_add_member((C *)0, "int added = 5;");
}
template <int> struct Tag {};
template <class T> struct W8 {
  static_assert(!requires { typename Tag<add_then_fail<W8>()>; });
  static_assert(add<W8>() == 1);
  int keep;
};
static_assert(sizeof(W8<int>) == 2 * sizeof(int));
static_assert(W8<int>{}.added == 5 && W8<int>{1, 6}.keep == 6);
