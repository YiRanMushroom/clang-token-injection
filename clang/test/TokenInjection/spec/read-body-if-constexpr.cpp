// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
//
// Spec 3a.2: a body read at the instantiation (with the option: it uses a
// macro) is template code with the arguments known: the branch of an if
// constexpr that the instantiation discards is not checked, as in standard
// C++. Main, 2026-12-17: the idiom stays protected, with and without a use.
#include <meta>
#include <string>
#include <type_traits>
using seq = std::meta::token_sequence;

consteval seq id_impl(seq, seq a) { return ^^{ (\(a)) }; }
consteval id!(...) = id_impl;

template <class T> constexpr int parity(const T &x) {
  if constexpr (std::is_integral_v<T>) return id!(x % 2);
  else return id!(x.size());
}
static_assert(parity(3) == 1);
int n = parity(std::string("ab"));

// Not used: nothing is read or checked.
template <class T> constexpr int unused(const T &x) {
  if constexpr (std::is_integral_v<T>) return id!(x % 2);
  else return id!(x.size());
}
