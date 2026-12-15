// recon/spec/behavior.md 3.7, example 5: a macro name that depends on a template parameter is an error in every position.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
using seq = token_sequence;

// Added: the macros the example names.
consteval seq zero_impl(seq, seq) { return ^^{ 0 }; }
consteval seq size_impl_any(seq, seq) { return ^^{ 0 }; }
template <class U> consteval seq size_impl(seq, seq) { return ^^{ sizeof(\(^^U)) }; }
consteval seq m_impl(seq, seq) { return ^^{ 5 }; }
@std::meta::macro consteval seq name(seq, seq) { return ^^{ 0 }; }   // name!(...) and obj.name!(...)
template <class U> consteval name!(...) = size_impl<U>;              // name<U>!(...)
template <class T> struct Base { consteval name!(...) = zero_impl; };
struct HasName { consteval name!(...) = zero_impl; };

template <class T>
struct Box : Base<T> {
  consteval m!(...) = m_impl;          // a member macro

  void f(T t) {
    T::name!(t);               // expected-error {{depends on a template parameter}}
    decltype(t)::name!(t);     // expected-error {{depends on a template parameter}}
    Base<T>::name!(t);         // expected-error {{depends on a template parameter}}

    Box::m!(t);                // OK: Box is the current instantiation; m is found now
    name!(t);                  // OK: an unqualified name, found now
    t.name!();                 // OK: the receiver takes no part in lookup
    name<T>!(t);               // expected-error {{its template arguments depend on a template parameter}} (restrictive 3a.5, P3294 bb3efe0: a macro template with a dependent argument cannot run at the definition)
  }
  // Added: the values of the OK calls.
  constexpr int ok(T t) const { return Box::m!(t) * 100 + name!(t) + t.name!(); }
};
static_assert(Box<HasName>{}.ok(HasName{}) == 500);
