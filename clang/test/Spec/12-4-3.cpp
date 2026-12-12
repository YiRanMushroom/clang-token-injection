// recon/spec/behavior.md 12.4, example 3: a specialization of an alias template is replaced with an alias of the same name.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <type_traits>
using namespace std::meta;

consteval decorator_result rep(info a) { return replace(^^{ using \(id(identifier_of(template_of(a)))) = long; }); }
template <class T> @rep using A = T;

A<int> x = 0;                        // long: rep ran when A<int> was formed
static_assert(std::is_same_v<A<char>, long>);

static_assert(std::is_same_v<decltype(x), long>);
static_assert(std::is_same_v<A<int>, long>);
