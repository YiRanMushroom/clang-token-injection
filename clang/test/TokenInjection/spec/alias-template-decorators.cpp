// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec 12.4: an alias template is decorated as a variable template.
#include <meta>
#include <type_traits>
using namespace std::meta;

// The example of 12.4.
consteval decorator_result rep(info a) { return replace(^^{ using \(a) = long; }); }
template <class T> @rep using A = T;

A<int> x = 0;                        // long: rep ran when A<int> was formed
static_assert(std::is_same_v<decltype(x), long>);
static_assert(std::is_same_v<A<char>, long>);

// keep(): the specialization names what the alias template gives.
consteval decorator_result k(info) { return keep(); }
template <class T> @k using K = T *;
static_assert(std::is_same_v<K<int>, int *>);

// The decorator's arguments may use the template parameters.
template <int N> consteval decorator_result arr(info a) {
  return replace(^^{ using \(a) = int[\(reflect_constant(N))]; });
}
template <class T> @arr<sizeof(T)> using Arr = T;
static_assert(std::is_same_v<Arr<long>, int[sizeof(long)]>);

// Once for each specialization, when it is first formed; define_outside.
consteval decorator_result once(info a) {
  return define_outside(^^{ constexpr int \(id("ran_", display_string_of(template_arguments_of(a)[0]))) = 1; });
}
template <class T> @once using O = T;
O<int> o1;
O<int> o2;
O<short> o3;
static_assert(ran_int + ran_short == 2);

// In a template: nothing until the arguments are known.
template <class T> struct User { A<T> m; };
static_assert(std::is_same_v<decltype(User<int>::m), long>);

// The replacing tokens declare an alias of the same name.
consteval decorator_result wrong(info) { return replace(^^{ using Other = long; }); }
template <class T> @wrong using W = T;   // expected-error {{same kind}}
W<int> w;
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
