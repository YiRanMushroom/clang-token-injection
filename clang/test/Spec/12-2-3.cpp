// recon/spec/behavior.md 12.2, example 3: replace for a specialization; the class the template gives must be valid first.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <meta>
#include <type_traits>
using namespace std::meta;

consteval decorator_result rep(info c) {
  return replace(^^{ struct \(id(identifier_of(template_of(c)))) { long replaced; }; });
}

template <class T> @rep struct V { T v; };   // expected-error {{field has incomplete type 'void'}}
V<int> ok;                           // replaced
V<void> bad;                         // expected-note {{in instantiation of template class 'V<void>' requested here}}

template <class T> constexpr bool has_v = requires { &T::v; };
static_assert(!has_v<V<int>>);
static_assert(std::is_same_v<decltype(ok.replaced), long>);
static_assert(nonstatic_data_members_of(^^V<int>, access_context::unchecked()).size() == 1);
// that specialization only
static_assert(std::is_same_v<decltype(V<char>::replaced), long> && !std::is_same_v<V<char>, V<int>>);
