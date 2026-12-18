// REQUIRES: cxx-stdlib
// RUN: %clangxx %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify=def -Xclang -verify-ignore-unexpected=note %s
// RUN: %clangxx %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support %s -o %t && %t
//
// SWEEP-STUDY-BUGS (siblings of FIX-MEMBER-MACRO-STATIC-IMPL, spec 3a.5): a
// member macro of a class template implemented by a static member function,
// called qualified and unqualified, in a default member initializer, a
// static member initializer, a nested class and through a dependent base.
// Default mode: an error at each call (decided by main); with the option:
// expanded for each specialization.
using seq = std::meta::token_sequence;
template <class T> struct Box {
  static consteval seq m_impl(seq, seq) { return ^^{ 42 }; }
  consteval m!(...) = m_impl;
  T f() { return Box::m!(); }                   // def-error {{call to macro 'm!' cannot be expanded in a template definition}}
  T g() { return m!(); }                        // unqualified; def-error {{call to macro 'm!' cannot be expanded in a template definition}}
  T x = Box::m!();                              // a default member initializer; def-error {{call to macro 'm!' cannot be expanded in a template definition}}
  static constexpr T s = Box::m!();             // a static member initializer; def-error {{call to macro 'm!' cannot be expanded in a template definition}} def-error {{constexpr variable 's' must be initialized by a constant expression}}
  struct In { T h() { return Box::m!(); } };    // a nested class; def-error {{call to macro 'm!' cannot be expanded in a template definition}}
};
template <class T> struct D : Box<T> {
  T k() { return Box<T>::m!(); }                // through a dependent base; def-error {{the name of macro 'm!' depends on a template parameter}}
};
int main() {
  Box<int> b;
  return b.f() + b.g() + b.x + Box<int>::s + Box<int>::In{}.h() + D<int>{}.k() == 6 * 42 ? 0 : 1;
}
