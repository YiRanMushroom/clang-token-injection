// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
//
// Spec 3a, 3a.2 (-fexperimental-macro-support): a function template's body is
// read for each specialization, when it is instantiated, with the template
// arguments known; blocks and macro calls in it run as in code that is not a
// template. At the definition the body is only delimited.
#include <meta>
using namespace std::meta;
using seq = token_sequence;

// A typed macro is chosen with the argument's actual type.
consteval seq int_impl(seq, seq) { return ^^{ 1 }; }
consteval seq long_impl(seq, seq) { return ^^{ 2 }; }
consteval pick!(int) = int_impl;
consteval pick!(long) = long_impl;
template <class T> constexpr int f(T t) { return pick!(t); }
static_assert(f(1) == 1 && f(1L) == 2);

// Also with a deduced return type.
template <class T> constexpr auto fa(T t) { return pick!(t) * 10; }
static_assert(fa(1) == 10 && fa(1L) == 20);

// A block in the body runs per specialization, with T known.
template <class T> constexpr int g() {
  consteval { queue_injection(^^{ return \(reflect_constant((int)sizeof(T))); }); }
}
static_assert(g<char>() == 1 && g<int>() == sizeof(int));

// Each specialization runs the macro once: a counter in a namespace.
namespace counter {}
consteval seq count_impl(seq, seq) {
  queue_injection(^^counter, ^^{ inline int hits = 0; });
  return ^^{ 0 };
}
consteval count!(...) = count_impl;
template <class T> constexpr int once() { return count!(); }
static_assert(once<int>() == 0);

// A body that is never instantiated never runs its macros.
consteval seq fail_impl(seq, seq) { throw "never"; }
consteval fail!(...) = fail_impl;
template <class T> void never_used() { fail!(); }

// Names: a macro declared after the template is not found (3a.1).
consteval seq later_impl(seq, seq) { return ^^{ 3 }; }
template <class T> int h(T t) { return later!(t); } // expected-error {{later!}}
consteval later!(int) = later_impl;
int hx = h(1); // expected-note {{in instantiation of}}

// A read of the same template while another is going on: fact<3> needs
// fact<2>, read and instantiated inside it. (Each read parses both branches
// of the if constexpr, as standard C++ parses a discarded statement in a
// template, so a macro there runs for fact<0> too.)
template <int N> constexpr int fact() {
  if constexpr (N == 0)
    return 1;
  else
    return N * fact<N - 1>() + 0 * pick!(N);
}
static_assert(fact<3>() == 6);

// A lambda in a kept body, read with each specialization.
template <class T> constexpr int via_lambda(T t) {
  return [&] { return pick!(t); }();
}
static_assert(via_lambda(1) == 1 && via_lambda(1L) == 2);

// A member of a class template defined outside its class.
template <class T> struct C {
  constexpr int m(T t) const;
};
template <class T> constexpr int C<T>::m(T t) const { return pick!(t) + 100; }
static_assert(C<int>{}.m(1) == 101 && C<long>{}.m(1) == 102);

// A body without macros or blocks is read at the definition, as before.
template <class T> constexpr T plain(T t) { return t + 1; }
static_assert(plain(1) == 2);
