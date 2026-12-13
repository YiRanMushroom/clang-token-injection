// recon/spec/behavior.md 3.3, example 5: a macro template may be specialized explicitly, not partially.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
#include <vector>
using seq = std::meta::token_sequence;
using namespace std::meta;

// Added: the primary template of example 3 and the implementations named.
template <class T> consteval seq first_impl(seq, seq a) { return ^^{ 0 }; }
template <class T> consteval first!(std::vector<T>) = first_impl<T>;
consteval seq first_bool(seq, seq) { return ^^{ 1 }; }
consteval seq first_char(seq, seq) { return ^^{ 2 }; }
template <class T> consteval seq first_ptr(seq, seq) { return ^^{ 3 }; }

template <> consteval first<bool>!(std::vector<bool>) = first_bool;     // OK: used for first!(vb), T = bool
template <> consteval first!(std::vector<char>) = first_char;         // OK: T = char, deduced
template <class T> consteval first<T*>!(std::vector<T*>) = first_ptr<T>;   // expected-error {{partial specialization}}

std::vector<bool> vb;
std::vector<char> vc;
std::vector<int> vi;
static_assert(first!(vb) == 1);
static_assert(first!(vc) == 2);
static_assert(first!(vi) == 0);
