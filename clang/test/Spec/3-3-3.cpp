// recon/spec/behavior.md 3.3, example 3: a macro may be a template: arguments deduced from the argument types or written at the call.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
#include <type_traits>
#include <vector>
using seq = std::meta::token_sequence;
using namespace std::meta;

template <class T> consteval seq first_impl(seq, seq a) { return ^^{ static_cast<\(^^T)>((\(a)).front()) }; }
template <class T> consteval first!(std::vector<T>) = first_impl<T>;

std::vector<int> v;
auto f1 = first!(v);                 // OK: T = int, deduced from v
auto f2 = first<int>!(v);            // OK: written
static_assert(std::is_same_v<decltype(f1), int> && std::is_same_v<decltype(f2), int>);
// Added: a T that differs from the type of front() and of a written argument.
std::vector<short> vs;
auto f3 = first!(vs);
static_assert(std::is_same_v<decltype(f3), short>);

@std::meta::macro                    // before the template-head: it works on the template (12.1)
template <class T>
consteval seq size_of_type(seq, seq) { return ^^{ sizeof(\(^^T)) }; }
// declares:  template <class T> consteval size_of_type!(...) = size_of_type<T>;

auto s1 = size_of_type<long>!();     // OK
static_assert(size_of_type<long>!() == sizeof(long) && size_of_type<char>!() == 1);
auto s2 = size_of_type!();           // expected-error {{no macro 'size_of_type!' accepts the arguments}}
