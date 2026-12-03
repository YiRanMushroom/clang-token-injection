// Converted from gcc/testsuite/g++.dg/token-injection/meta-invoke.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// std::meta::invoke<R> (fn, args...) and std::meta::invoke_reflect (fn,
// args...): call what a reflection that need not be a constant designates
// (a function, a function template with deduction, a specialization made
// by substitute, a static member function).  An info argument where the
// parameter is not info is the value it reflects.

#include <meta>
#include <string>

using std::meta::info;
using std::meta::invoke;
using std::meta::invoke_reflect;
using std::meta::reflect_constant;

constexpr int square (int x) { return x * x; }
template <class T> constexpr T twice (T x) { return x + x; }
consteval int sum (info a, int b) { return std::meta::extract<int> (a) + b; }
consteval bool is_int (info t) { return t == ^^int; }
struct S
{
  static constexpr int inc (int x) { return x + 1; }
  static constexpr int dbl (int x) { return 2 * x; }
  int m;
};
enum class E { a, b };
constexpr E pick (int i) { return i ? E::b : E::a; }
struct P { int x; int y; };
constexpr P mk (int a) { return { a, a + 1 }; }
constexpr std::string str (int n) { return std::string (n, 'x'); }
constexpr int g = 7;
constexpr const int &ref () { return g; }
constexpr void nothing (int) { }
constexpr int h = 5;

// fn as a parameter of a consteval function.
consteval int call_with (info f, int x) { return invoke<int> (f, x); }
static_assert (call_with (^^square, 5) == 25);
static_assert (call_with (^^S::inc, 5) == 6);

// In a plain for over members_of: the static member functions of S.
consteval int
apply_all (int x)
{
  int n = 0;
  for (info m : std::meta::members_of (^^S,
				       std::meta::access_context::current ()))
    if (std::meta::is_function (m) && std::meta::is_static_member (m))
      n += invoke<int> (m, x);
  return n;
}
static_assert (apply_all (10) == 11 + 20);

// Function template: deduction from the arguments.
static_assert (invoke<int> (^^twice, 4) == 8);
static_assert (invoke<double> (^^twice, 1.5) == 3.0);
// substitute, then invoke: explicit template arguments.
static_assert (invoke<long> (std::meta::substitute (^^twice, {^^long}), 21)
	       == 42);
static_assert (invoke<int> (std::meta::substitute (^^std::meta::extract,
						    {^^int}),
			    reflect_constant (42)) == 42);
static_assert (invoke<bool> (std::meta::substitute (^^std::meta::extract,
						     {^^bool}),
			     reflect_constant (true)));

// Reflections as values: a parameter that is not info gets the value,
// an info parameter the reflection, a dependent one the value of a value
// or object reflection.
static_assert (invoke<int> (^^square, reflect_constant (6)) == 36);
static_assert (invoke<int> (^^square, ^^h) == 25);	// a variable
static_assert (invoke<int> (^^twice, reflect_constant (6)) == 12);
static_assert (invoke<int> (^^sum, reflect_constant (6), 1) == 7);
static_assert (invoke<int> (^^sum, reflect_constant (6),
			    reflect_constant (2)) == 8);
static_assert (invoke<bool> (^^is_int, ^^int));
static_assert (invoke<int> (^^S::inc, reflect_constant (1)) == 2);

// Results.
static_assert (invoke<E> (^^pick, 1) == E::b);
static_assert (invoke<const E> (^^pick, 0) == E::a);
static_assert (invoke<std::string> (^^str, 3) == "xxx");
static_assert (invoke<std::string> (^^str, 40).size () == 40);
static_assert (invoke<int> (^^ref) == 7);
static_assert ((invoke<void> (^^nothing, 1), true));
static_assert ((invoke<void> (^^square, 1), true));	// discarded
// invoke_reflect: reflect_constant of a structural value, reflect_object
// of a referenced object with static storage duration, the null
// reflection for void.
static_assert (invoke_reflect (^^square, 3) == reflect_constant (9));
static_assert (invoke_reflect (^^pick, 1) == reflect_constant (E::b));
static_assert (std::meta::extract<P> (invoke_reflect (^^mk, 3)).y == 4);
static_assert (invoke_reflect (^^ref) == std::meta::reflect_object (g));
static_assert (invoke_reflect (^^nothing, 1) == info {});
static_assert (invoke_reflect (^^twice, reflect_constant (2))
	       == reflect_constant (4));
