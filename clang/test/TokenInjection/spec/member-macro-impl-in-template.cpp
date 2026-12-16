// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify=def %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -verify=withopt -DWITH_OPTION %s

// Restrictive 3a.5: a member macro of a class template whose implementation
// is a static member of it depends on a template parameter through it (there
// is no Box<int>::m_impl at the definition): ill-formed by default; with the
// option the call is read in each specialization, with its own m_impl.
#include <meta>
using seq = std::meta::token_sequence;
template <class T>
struct Box {
  static consteval seq m_impl(seq, seq) { return ^^{ 42 }; } // def-note {{implementation of macro 'm!' declared here}}
  consteval m!(...) = m_impl;
  constexpr T f() const { return Box::m!(); } // def-error {{macro 'm!' depends on a template parameter through its implementation 'Box<T>::m_impl', so it cannot be expanded at the definition}}
};
consteval seq n_impl(seq, seq) { return ^^{ 7 }; }
template <class T>
struct Other {
  consteval n!(...) = n_impl; // an implementation outside the template
  constexpr T f() const { return Other::n!(); }
};
struct Plain {
  static consteval seq m_impl(seq, seq) { return ^^{ 42 }; }
  consteval m!(...) = m_impl;
  constexpr int f() const { return Plain::m!(); }
};
static_assert(Plain{}.f() == 42 && Other<int>{}.f() == 7);
#ifdef WITH_OPTION
static_assert(Box<int>{}.f() == 42 && Box<long>{}.f() == 42);
#endif
// withopt-no-diagnostics
