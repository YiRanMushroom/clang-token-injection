// Converted from gcc/testsuite/g++.dg/token-reflections/class-definition-templates.C by dg2lit.py
// XFAIL: *
// clang: needs the token reflection functions (T7-REC).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// project extension X1 — class templates: the member-specification of the definition a specialization is instantiated from (primary, partial or explicit specialization), unsubstituted

#include <meta>

template <class T, int N = 3>
struct Box {
  T value = T(N);
  T get() const { return value; }
  struct Inner { T in; };
  template <class U> struct MT { U u; T t; };
};
template <class T, int N>
struct Box<T*, N> {
  T* pointer = nullptr;
};
template <>
struct Box<char, 1> {
  char only;
};

consteval std::meta::token_sequence spec(std::meta::info c) {
  return member_specification_tokens_of(class_definition_of(c));
}

// The template: the primary template's definition.
static_assert(spec(^^Box)
	      == ^^{ T value = T(N); T get() const { return value; } struct Inner { T in; };
		     template <class U> struct MT { U u; T t; }; });
// A specialization instantiated from the primary template: the same tokens,
// `T' and `N' as written.
static_assert(spec(^^Box<int>) == spec(^^Box));
static_assert(spec(^^Box<long, 5>) == spec(^^Box));
// ... from the partial specialization.
static_assert(spec(^^Box<int*>) == ^^{ T* pointer = nullptr; });
static_assert(spec(^^Box<int**, 7>) == ^^{ T* pointer = nullptr; });
// The explicit specialization.
static_assert(spec(^^Box<char, 1>) == ^^{ char only; });
static_assert(spec(^^Box<char, 2>) == spec(^^Box));

// DECIDED: one definition reflection per class, as for function bodies:
// two specializations are two classes even with the same tokens.
static_assert(class_definition_of(^^Box<int>) == class_definition_of(^^Box<int, 3>));
static_assert(class_definition_of(^^Box<int>) != class_definition_of(^^Box<long>));
static_assert(class_definition_of(^^Box<int>) != class_definition_of(^^Box));
static_assert(is_class_definition(class_definition_of(^^Box)));

// Asking does not need the specialization to have been used before.
template <class T> struct Fresh { T member[2]; };
static_assert(spec(^^Fresh<short>) == ^^{ T member[2]; });

// Member classes and member class templates of a specialization.
static_assert(spec(^^Box<int>::Inner) == ^^{ T in; });
static_assert(spec(^^Box<int>::MT) == ^^{ U u; T t; });
static_assert(spec(^^Box<int>::MT<long>) == ^^{ U u; T t; });

// A partial specialization that is defined after the primary was used for
// other arguments.
template <class T> struct Seq { T one; };
static_assert(spec(^^Seq<int>) == ^^{ T one; });
template <class T> struct Seq<T&> { T* ref; };
static_assert(spec(^^Seq<int&>) == ^^{ T* ref; });
static_assert(spec(^^Seq) == ^^{ T one; });

// A variadic class template.
template <class... Ts> struct Pack { Pack<Ts*...>* next; static constexpr int n = sizeof...(Ts); };
static_assert(spec(^^Pack<>) == ^^{ Pack<Ts*...>* next; static constexpr int n = sizeof...(Ts); });
static_assert(spec(^^Pack<int, char>) == spec(^^Pack));
