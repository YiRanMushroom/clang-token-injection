// recon/spec/behavior.md 11.3, 12.4 (FIX-12-4-LOCAL-ALIAS-NONDEP): an alias of a template whose decorator
// replaces it for each specialization: a lookup at the definition found the template's declaration, not
// the instantiation's, so it does not count; in the instantiation every later use, dependent or not,
// means the replacement.
// expected-no-diagnostics

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <meta>
using namespace std::meta;

consteval decorator_result ra(info v) { return replace(^^{ using \(id(identifier_of(v))) = long; }); }

// A local alias of a function template, used in ways that do not depend on T.
template <class T> constexpr int local() { @ra using A = int; return sizeof(A); }
template <class T> constexpr int array() { @ra using A = int; A a[sizeof(A)] = {}; return sizeof(a) / sizeof(A); }
template <class T> constexpr int pointer() { @ra using A = int; A *p = nullptr; return sizeof(*p); }
static_assert(local<int>() == 8 && array<int>() == 8 && pointer<int>() == 8);

// In lambdas: in a template, and a generic one outside a template.
template <class T> constexpr int lambda() { return [] { @ra using A = int; return (int)sizeof(A); }(); }
template <class T> constexpr int generic() { return [](auto) { @ra using A = int; return (int)sizeof(A); }(0); }
constexpr int outside() { return [](auto) { @ra using A = int; return (int)sizeof(A); }(0); }
static_assert(lambda<int>() == 8 && generic<int>() == 8 && outside() == 8);

// A member alias of a class template.
template <class T> struct S { @ra using A = int; A m; static constexpr int f() { return sizeof(A); } };
static_assert(S<int>::f() == 8 && sizeof(S<int>::A) == 8 && sizeof(S<int>) == 8);
