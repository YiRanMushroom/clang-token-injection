// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
//
// Spec 3a.2 (-fexperimental-macro-support): a generic lambda is a template.
// Without a capture-default its body is read when its call operator is
// instantiated, with its own parameter types known. With one, the body is
// read where the lambda is, so that the implicit captures are known when the
// closure is made: a macro call there that depends on the lambda's own
// parameters is ill-formed.
#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval seq int_impl(seq, seq) { return ^^{ 1 }; }
consteval seq long_impl(seq, seq) { return ^^{ 2 }; }
consteval pick!(int) = int_impl;
consteval pick!(long) = long_impl;

// No capture-default, in a template and outside one.
template <class T> constexpr int in_template(T t) {
  auto l = [](auto x) { return pick!(x); };
  return l(t);
}
static_assert(in_template(1) == 1 && in_template(1L) == 2);
constexpr int outside() {
  auto l = [](auto x) { return pick!(x); };
  return l(1) + l(1L);
}
static_assert(outside() == 3);

// Explicit captures are fine.
constexpr int explicit_capture() {
  int k = 10;
  auto l = [k](auto x) { return pick!(x) + k; };
  return l(1L);
}
static_assert(explicit_capture() == 12);

// A statement macro whose choice needs x: the body is read with x's type.
consteval seq st_int(seq, seq) { return ^^{ return 10; }; }
consteval seq st_long(seq, seq) { return ^^{ return 20; }; }
consteval st!(int) = st_int;
consteval st!(long) = st_long;
constexpr int statement_macro() {
  auto l = [](auto x) -> int { st!(x); };
  return l(1) + l(1L);
}
static_assert(statement_macro() == 30);

// A block that needs x's type runs for each specialization.
constexpr int block() {
  auto l = [](auto x) {
    consteval { queue_injection(^^{ return \(reflect_constant((int)sizeof(decltype(x)))); }); }
  };
  return l('a') + l(1);
}
static_assert(block() == 1 + sizeof(int));

// In a function template, with an explicit capture and the outer parameter.
template <class T> constexpr int nested(T t) {
  int k = 100;
  auto l = [k, t](auto x) -> int { st!(x); };
  return l(t) + k;
}
static_assert(nested(1) == 110 && nested(1L) == 120);

// A generic lambda that is never called never runs its macros.
consteval seq fail_impl(seq, seq) { throw "never"; }
consteval fail!(...) = fail_impl;
inline auto never_called = [](auto x) { fail!(x); };

// A capture-default: the macro's choice depends on x.
int with_default() {
  int k = 0;
  auto l = [&](auto x) -> int { return pick!(x) + k; }; // expected-error {{cannot determine what the default capture of this lambda captures: the call of macro 'pick!' depends on the type of lambda parameter 'x'}} \
                                                 // expected-note {{list the captures explicitly}}
  return l(1);
}

// A capture-default and a macro that does not depend on the parameters.
constexpr int default_ok() {
  int k = 5;
  auto l = [=](auto x) { return pick!(1) + k + (int)sizeof(x); };
  return l('a');
}
static_assert(default_ok() == 7);
