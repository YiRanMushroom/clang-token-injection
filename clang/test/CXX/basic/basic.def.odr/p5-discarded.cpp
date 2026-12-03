// RUN: %clang_cc1 -std=c++26 -fexperimental-new-constant-interpreter -fsyntax-only -Wno-unused-value -verify %s

// [basic.def.odr]p5 (CWG712): a variable x named by e is not odr-used if x is
// of non-reference type and e is an element of the set of potential results of
// a discarded-value expression to which the lvalue-to-rvalue conversion is not
// applied. Clang, like GCC, applies this to variables usable in constant
// expressions; other variables are odr-used where they are named.

struct S { int m; };

void lambdas() {
  constexpr int r = 1;
  const int c = 2;
  constexpr S s{1};
  constexpr int arr[2] = {1, 2};
  static_assert(sizeof([] { r; }) == 1);
  [] { (void)r; };
  [] { c; };
  [] { (r, 0); };
  [] { (0, r); };
  [] { true ? r : c; };
  [] { s; };
  [] { s.m; };
  [] { (void)s.m; };
  [] { arr[0]; };
  [] { for (;; r) break; };
}

void consteval_blocks() {
  constexpr int r = 1;
  consteval { r; }
  consteval { (void)r; }
  consteval { int x = r; }
}

template <class T> void dependent() {
  constexpr T v = 3;
  [] { v; (void)v; };
  consteval { v; }
}
template void dependent<int>();

void local_class() {
  const int a = 1;
  struct Inner {
    void f() { a; (void)a; }
  };
}

// Still odr-uses.
void not_constant() {
  int x = 2; // expected-note 2{{declared here}}
  [] { x; }; // expected-error {{variable 'x' cannot be implicitly captured in a lambda with no capture-default specified}} \
             // expected-note {{lambda expression begins here}} \
             // expected-note 4{{capture}}
  [] { (void)x; }; // expected-error {{variable 'x' cannot be implicitly captured in a lambda with no capture-default specified}} \
                   // expected-note {{lambda expression begins here}} \
                   // expected-note 4{{capture}}
}

void reference_to_non_constant() {
  int x = 2;
  const int &cr = x; // expected-note {{declared here}}
  [] { cr; }; // expected-error {{variable 'cr' cannot be implicitly captured in a lambda with no capture-default specified}} \
              // expected-note {{lambda expression begins here}} \
              // expected-note 4{{capture}}
}

void volatile_read() {
  // The lvalue-to-rvalue conversion is applied to a discarded volatile
  // id-expression.
  constexpr volatile int vr = 1; // expected-note {{declared here}}
  [] { vr; }; // expected-error {{variable 'vr' cannot be implicitly captured in a lambda with no capture-default specified}} \
              // expected-note {{lambda expression begins here}} \
              // expected-note 4{{capture}}
}
