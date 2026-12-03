// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
// expected-no-diagnostics

// Expansion statements (P1306) in function templates: the body refers to
// parameters and locals of the template, declares locals used in nested
// blocks, and has a class-typed expansion variable. A non-dependent expansion
// is expanded when the template is defined (only the expansion index is
// substituted; the template's own parameters map to themselves); a dependent
// one when it is instantiated. (FIX-R9-EXPANSION-SCOPE; the GCC fork accepts
// all of these.)

template <class E> constexpr int ret_e(E v) {
  template for (constexpr int e : {1, 2}) {
    if (v == e) {
      return e;
    }
  }
  return 0;
}
static_assert(ret_e(2) == 2);

template <class E> constexpr int local_outer(E v) {
  template for (constexpr int e : {1, 2}) {
    constexpr int n = e;
    if (v == e) {
      return n;
    }
  }
  return 0;
}
static_assert(local_outer(2) == 2);

template <class E> constexpr int local_inner(E v) {
  template for (constexpr int e : {1, 2}) {
    if (v == e) {
      constexpr int n = e * 10;
      return n;
    }
  }
  return 0;
}
static_assert(local_inner(2) == 20);

template <class E> constexpr int in_while(E v) {
  int k = 100;
  template for (constexpr int e : {1, 2}) {
    int n = e;
    while (v == e) {
      return n + k;
    }
  }
  return 0;
}
static_assert(in_while(1) == 101);

struct S {
  int x;
  constexpr int get() const { return x; }
};
template <class E> constexpr int class_var(E v) {
  template for (constexpr S e : {S{1}, S{2}}) {
    constexpr int n = e.get();
    if (v == e.x) {
      return n;
    }
  }
  return 0;
}
static_assert(class_var(2) == 2);

// Dependent ranges: expanded at instantiation.
enum class Color { red, green, blue };
template <class E> constexpr int dep_index(E v) {
  int i = 0;
  template for (constexpr E e : {E::red, E::green, E::blue}) {
    constexpr int self = static_cast<int>(e);
    if (v == e) {
      return self + i * 0;
    }
    ++i;
  }
  return -1;
}
static_assert(dep_index(Color::blue) == 2);

struct W {
  int v;
  constexpr int get() const { return v; }
};
template <class E> constexpr int dep_class_var(E v) {
  template for (constexpr W w : {W{static_cast<int>(E::red)}, W{static_cast<int>(E::green)}}) {
    constexpr int got = w.get();
    if (static_cast<int>(v) == got) {
      return got + 10;
    }
  }
  return -1;
}
static_assert(dep_class_var(Color::green) == 11);

// A local of the expansion body returned by value is an NRVO candidate; its
// enclosing function is the one outside the expansion statement
// (FIX-R9-NRVO-EXPANSION: crashed instantiating it, upstream too; metalib
// enumerator_test name_of).
struct N {
  int v;
  constexpr N(int x) : v(x) {}
  constexpr N(const N &o) : v(o.v) {}
};
template <class T> constexpr N nrvo_nondep(T t) {
  template for (constexpr int e : {1, 2}) {
    constexpr N n = e;
    if (t == e)
      return n;
  }
  return N(0);
}
static_assert(nrvo_nondep(2).v == 2);
template <class E> constexpr N nrvo_dep(E v) {
  template for (constexpr W w : {W{static_cast<int>(E::red)}, W{static_cast<int>(E::blue)}}) {
    constexpr N n = w.get();
    if (static_cast<int>(v) == n.v)
      return n;
  }
  return N(-1);
}
static_assert(nrvo_dep(Color::blue).v == 2);
