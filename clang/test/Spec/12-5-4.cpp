// recon/spec/behavior.md 12.5, example 4: a template with a decorator before its head cannot be partially
// specialized either (user, 2026-12-05).

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;

consteval decorator_result hashable(info) { return keep(); }   // added: a decorator

@hashable template <class T> struct Box { T v; };
template <class T> struct Box<T*> { T* p; };   // expected-error {{a template that has decorators cannot be partially specialized}}
