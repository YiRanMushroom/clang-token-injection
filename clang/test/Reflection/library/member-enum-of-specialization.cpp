// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Xclang -verify %s
// expected-no-diagnostics

// A member enumeration of a class template specialization whose underlying
// type is fixed (a scoped one, or one with an enum-base) is complete without
// its definition. enumerators_of and is_enumerable_type need the definition,
// so they instantiate it ([temp.inst]), as naming an enumerator does.

#include <meta>

template <class T> struct Box {
  enum class Kind { Empty, Full };
  enum Fixed : int { F1, F2, F3 };
  enum Plain { P1 };
  Kind k;
};

static_assert(std::meta::enumerators_of(^^Box<int>::Kind).size() == 2);
static_assert(std::meta::enumerators_of(^^Box<int>::Fixed).size() == 3);
static_assert(std::meta::enumerators_of(^^Box<int>::Plain).size() == 1);
static_assert(std::meta::identifier_of(
                  std::meta::enumerators_of(^^Box<int>::Kind)[1]) == "Full");

// is_enumerable_type first, on a specialization not used before.
static_assert(std::meta::is_enumerable_type(^^Box<char>::Kind));
static_assert(std::meta::is_enumerable_type(^^Box<char>::Fixed));
static_assert(std::meta::enumerators_of(^^Box<char>::Kind).size() == 2);

// An explicit specialization of the member enumeration that is only declared
// has no definition to instantiate.
template <> enum class Box<long>::Kind : int;
static_assert(!std::meta::is_enumerable_type(^^Box<long>::Kind));
template <> enum class Box<long>::Kind : int { A, B, C };
static_assert(std::meta::enumerators_of(^^Box<long>::Kind).size() == 3);

// Dependent: at each instantiation of a function template.
template <class T> consteval auto kinds() {
  return std::meta::enumerators_of(^^typename Box<T>::Kind).size();
}
static_assert(kinds<double>() == 2);
