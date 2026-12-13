// recon/spec/behavior.md 3.7 (SPEC-FE-REVIEW-1213): a call of a macro template whose template arguments
// depend on a template parameter outside an expression cannot run at the definition (the error of 2.6);
// in a type, decltype(name<T>!()) works.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using namespace std::meta;
using seq = token_sequence;
@std::meta::macro template <class T> consteval seq size_of_type(seq, seq) { return ^^{ sizeof(\(^^T)) }; }
@std::meta::macro template <class T> consteval seq type_of(seq, seq) { return ^^{ \(^^T) }; }
@std::meta::macro template <class T> consteval seq member_of(seq, seq) { return ^^{ \(^^T) m; }; }
// In an expression: waits for the instantiation.
template <class T> struct E { static constexpr auto n = size_of_type<T>!(); };
static_assert(E<long>::n == sizeof(long));
// In a type: decltype(...) of the expression works.
template <class T> struct R { decltype(size_of_type<T>!()) y; };
R<int> r;
// In a type without decltype: the error of 2.6 at the definition.
template <class T> struct P { type_of<T>!() x; };  // expected-error {{the call of expression macro 'type_of!' cannot be expanded here: its template arguments depend on a template parameter}} expected-error {{a type specifier is required}}
// As a member declaration: the same.
template <class T> struct Q { member_of<T>!(); };  // expected-error {{the call of expression macro 'member_of!' cannot be expanded here: its template arguments depend on a template parameter}}
