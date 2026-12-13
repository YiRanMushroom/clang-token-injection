// recon/spec/behavior.md 1.3, example 3: ^^T of a pack expands as any pack; unexpanded it is an error.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <array>
#include <meta>
using namespace std::meta;
using seq = token_sequence;

template <class... T> constexpr std::array<info, sizeof...(T)> types = { ^^T... };
static_assert(types<int, long>[0] == (^^int) && types<int, long>[1] == ^^long);   // OK (`^^int &&` alone would read as the type int&&)
template <class... T> constexpr info r = ^^T;        // expected-error {{unexpanded parameter pack}}
