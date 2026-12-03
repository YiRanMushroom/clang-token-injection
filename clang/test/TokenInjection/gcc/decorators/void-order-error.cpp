// Converted from gcc/testsuite/g++.dg/decorators/void-order-error.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -fdecorator-eager-instantiation -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Instantiation order for void decorators: completing a specialization named as a template argument is an implicit instantiation; if it is ill-formed there, that is an error

#include <meta>
#include <functional>

consteval void hashable_fin(std::meta::info cls) {
  std::meta::queue_injection(^^{
    template <> struct std::hash<\(cls)> {
      std::size_t operator()(const \(cls)&) const { return 0; }
    };
  });
}
consteval std::meta::decorator_result hashable(std::meta::info) { return std::meta::on_finalize(^^hashable_fin); }
template <class T> @hashable struct Box { T v; };  // expected-error {{incomplete type}}

struct S;
using H = std::hash<Box<S>>;
