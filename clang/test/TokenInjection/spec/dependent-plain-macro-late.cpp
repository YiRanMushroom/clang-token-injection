// Spec 3.10 (MACRO-5, review B3; -fexperimental-macro-support): a qualified
// name with a dependent left side (T::X) of a macro declared without '!' is
// looked up with T known in a part read at the instantiation for another
// reason, and expands there. T::X alone does not make a part late: there it
// is an ordinary dependent name, an error when it finds the macro.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
#include <meta>
using seq = std::meta::token_sequence;
consteval seq one(seq, seq) { return ^^{ 1 }; }
consteval seq zero(seq, seq) { return ^^{ 0 }; }
consteval z!(...) = zero;
struct H { consteval X(...) = one; };
template <class T> constexpr int late() { return z!() + T::X; }
static_assert(late<H>() == 1);
template <class T> constexpr int late2() { int r = T::X; z!(); return r + T::X; }
static_assert(late2<H>() == 2);
template <class T> constexpr int early() { return T::X; } // expected-error {{'X' is a macro declared without '!' that is not visible where the template is defined}}
static_assert(early<H>() == 1); // expected-note {{in instantiation of function template specialization 'early<H>' requested here}}
                                // expected-error@-1 {{static assertion expression is not an integral constant expression}}
