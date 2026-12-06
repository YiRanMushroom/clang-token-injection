// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec 3.6: operator macros declared as members are candidates as member
// operator functions are, also for [] and () with '...'; members and
// non-members rank together as functions.
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

// The expansions use the object only in sizeof, so they are constant for
// any object.
consteval seq idx(seq l, seq r) { return ^^{ (sizeof(\(l)) + 100) }; }
consteval seq cal(seq l, seq r) { return ^^{ (sizeof(\(l)) + 200) }; }
consteval seq pl(seq l, seq r) { return ^^{ (sizeof(\(l)) + sizeof(\(r))) }; }

struct W {
  int v;
  consteval operator[](...) = idx;
  consteval operator()(...) = cal;
  consteval operator+(W) = pl;
};
W a{1}, b{2};
static_assert(a + b == 2 * sizeof(int));
static_assert(a[from 1 to 3] == 100 + sizeof(int));      // the tokens are not parsed
static_assert(a(any tokens here) == 200 + sizeof(int));

// Inherited from a base class.
struct D : W { };
D d;
static_assert(d[anything] == 100 + sizeof(int));

// The implicit object parameter of a member is non-const, as for a member
// function declared without const: not viable for a const object, which
// takes the non-member.
consteval seq one(seq, seq) { return ^^{ 1 }; }
consteval seq two(seq, seq) { return ^^{ 2 }; }
struct M {
  consteval operator[](...) = one;
};
consteval operator[](const M &, ...) = two;
const M cm{};
static_assert(cm[x y] == 2);

// Ranked together: for a non-const object the member binds without adding
// const, so it is better than the non-member taking const M&.
M m;
static_assert(m[z] == 1);

// An explicit object parameter.
consteval seq three(seq, seq) { return ^^{ 3 }; }
struct E {
  consteval operator[](this const E &, ...) = three;
};
constexpr E e;
static_assert(e[q r s] == 3);

// Ambiguous between a member and a non-member that bind equally.
struct A {
  consteval operator[](...) = one;
};
consteval operator[](A &, ...) = two;
A amb;
int ia = amb[w];          // expected-error {{use of overloaded operator '[]' is ambiguous}}
