// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fdecorators -fexperimental-macro-support -fsyntax-only -verify %s
// expected-no-diagnostics

// Spec 3a.3 (WARN-BASE-MEMBER-HIDDEN-LATER): a member of an anonymous union
// of a partial specialization, named in its destructor (libc++'s
// __optional_destruct_base, '__val_.~T()'), is a member of the class itself:
// nothing is hidden, and an unnamed member is never hidden.
template <class T, bool = true> struct O;
template <class T> struct O<T, true> {
  union { char c; T v; };
  bool e = true;
  constexpr O() : c() {}
  ~O() { if (!e) v.~T(); }
  int get() { return e ? 0 : v; }
};
O<int> o;
int g = o.get();

struct S { int s; ~S() {} };
template <class T> struct D : O<T> {
  ~D() {}
};
D<S> d;
