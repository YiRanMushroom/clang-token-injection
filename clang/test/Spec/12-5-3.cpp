// recon/spec/behavior.md 12.5, example 3: partial specializations and decorators do not go together.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;

consteval decorator_result d(info) { return keep(); }

template <class T> @d struct P { };
template <class T> struct P<T*> { };         // expected-error {{a template that has decorators cannot be partially specialized}}

template <class T> struct Q { };
template <class T> @d struct Q<T*> { };      // expected-error {{a partial specialization cannot be decorated}}
@d template <class T> struct Q<T**> { };     // expected-error {{a partial specialization cannot be decorated}}
