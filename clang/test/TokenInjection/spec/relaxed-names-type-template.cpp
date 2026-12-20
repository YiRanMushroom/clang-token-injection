// Spec 3a.6 (-fexperimental-macro-support -frelaxed-dependent-names): in a
// part read at the instantiation, a dependent template-id that names a type
// (a class or alias template of the known scope) needs neither 'typename'
// nor 'template': T::tmpl<int> p;, typename T::tmpl<long> q;,
// T::template cls<int> c; and T::cls<int> d; in a body, also in the body of
// a member function of a class template, and in the member declarations of
// a class template, whose member list is then read at the instantiation.
// Without the option, or with it but
// without -fexperimental-macro-support, they are the errors of standard C++.
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fexperimental-macro-support -frelaxed-dependent-names -fsyntax-only -verify=relaxed %s
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fexperimental-macro-support -fsyntax-only -verify=strict %s
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -frelaxed-dependent-names -fsyntax-only -verify=strict %s
// relaxed-no-diagnostics
// strict-note@*:* 0+ {{}}
struct A {
  template <class U> using tmpl = U *;
  template <class U> struct cls { U v; };
};
template <class T> constexpr int f() {
  T::tmpl<int> p = nullptr;           // strict-error {{use 'template' keyword}} strict-error {{expected ';'}} strict-error {{undeclared identifier 'p'}} strict-error {{expected to be a non-type template}}
  typename T::tmpl<long> q = nullptr; // strict-error {{use 'template' keyword}}
  T::template cls<int> c{4};          // strict-error {{expected ';'}} strict-error {{undeclared identifier 'c'}} strict-error {{expected to be a non-type template}}
  T::cls<int> d{5};                   // strict-error {{use 'template' keyword}} strict-error {{expected ';'}} strict-error {{undeclared identifier 'd'}} strict-error {{expected to be a non-type template}}
  return c.v + d.v + (p == nullptr) + (q == nullptr); // strict-error 3 {{undeclared identifier}}
}
static_assert(f<A>() == 11); // strict-error {{not an integral constant expression}}
template <class T> struct M {
  constexpr int g() const {
    T::cls<int> d{6};                 // strict-error {{use 'template' keyword}} strict-error {{expected ';'}} strict-error {{undeclared identifier 'd'}} strict-error {{expected to be a non-type template}}
    return d.v;                       // strict-error {{undeclared identifier 'd'}}
  }
};
static_assert(M<A>{}.g() == 6); // strict-error {{not an integral constant expression}}

struct B {
  template <class U> struct cls { U v; };
  template <int N> static constexpr int get() { return N; }
};
template <class T> struct Mem {
  T::cls<int> a{7};             // strict-error {{use 'template' keyword}}
  typename T::cls<long> b{8};   // strict-error {{use 'template' keyword}}
  int c = T::get<9>();          // strict-error {{missing 'template' keyword}}
  constexpr int sum() const { return a.v + b.v + c; }
};
static_assert(Mem<B>{}.sum() == 24);
