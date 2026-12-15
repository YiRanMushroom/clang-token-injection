// recon/spec/behavior.md 12.5, example 4: a template with a decorator before its head may be partially
// specialized too (review [3.11], user 2026-12-14; replaces the ban of 2026-12-05).
// expected-no-diagnostics

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;

consteval decorator_result hashable(info) { return keep(); }   // added: a decorator

@hashable template <class T> struct Box { T v; };
template <class T> struct Box<T*> { T* p; };   // OK
static_assert(sizeof(Box<int*>) == sizeof(int*));
