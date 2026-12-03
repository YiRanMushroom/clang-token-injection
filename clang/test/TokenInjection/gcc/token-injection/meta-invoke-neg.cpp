// Converted from gcc/testsuite/g++.dg/token-injection/meta-invoke-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// std::meta::invoke / invoke_reflect: failures.  Wrong arguments, a
// reflection that is not a function, a wrong R and a result that cannot be
// reflected throw std::meta::exception; an exception of the callee
// propagates; a callee that is not constant is the usual error.

#include <meta>
#include <string>
#include <string_view>
#include <vector>

using std::meta::info;

constexpr int square (int x) { return x * x; }
template <class T> constexpr T twice (T x) { return x + x; }
struct S { constexpr int mem (int x) const { return x; } int d; };
constexpr std::string str (int n) { return std::string (n, 'x'); }
constexpr std::vector<int> vec () { return { 1, 2 }; }
constexpr const int &id (const int &x) { return x; }
constexpr int thrower (int x) { if (x) throw x + 1; return 0; }
consteval int meta_thrower (int)
{ throw std::meta::exception (u8"from the callee", ^^int); }
int runtime_only (int x) { return x; }
namespace ns { }

// The message of the std::meta::exception F throws.
template <class F>
consteval std::string
what_of (F f)
{
  try { f (); }
  catch (const std::meta::exception &e) { return e.what (); }
  return "no exception";
}
#define fails_with(F, MSG) what_of (F) == MSG, what_of (F)

// Not a function.
static_assert (fails_with ([] { std::meta::invoke<int> (^^ns, 1); },
  "invoke: 'ns' is not a function or function template"));
static_assert (fails_with ([] { std::meta::invoke_reflect (^^int); },
  "invoke_reflect: 'int' is not a function or function template"));
static_assert (fails_with ([] { std::meta::invoke<int> (^^S::mem, 1); },
  "invoke: 'S::mem' is a non-static member function"));
// No overload matches; deduction failure.
static_assert (fails_with ([] { std::meta::invoke<int> (^^square, "x"); },
  "invoke: no overload matches these arguments (deduction or conversion "
  "failed)"));
static_assert (fails_with ([] { std::meta::invoke<int> (^^twice); },
  "invoke: no overload matches these arguments (deduction or conversion "
  "failed)"));
// A reflection passed where a value is needed that is not one.
static_assert (fails_with ([] { std::meta::invoke<int> (^^square, ^^int); },
  "invoke: argument 1: 'int' is not a reflection of a value, object, "
  "variable or enumerator"));
// Wrong R.
static_assert (fails_with ([] { std::meta::invoke<long> (^^square, 2); },
  "invoke: the result type is 'int', not 'long int'"));
static_assert (fails_with ([] { std::meta::invoke<int> (^^str, 2); },
  "invoke: the result type is 'std::string', not 'int'"));
// invoke_reflect of a value of a non-structural type, of a reference to an
// object without static storage duration.
static_assert (fails_with ([] { std::meta::invoke_reflect (^^str, 2); },
  "invoke_reflect: the result type 'std::string' is not "
  "a structural type: its value cannot be reflected (use invoke<R> to get it "
  "by value)"));
static_assert (fails_with ([] { std::meta::invoke_reflect (^^vec); },
  "invoke_reflect: the result type 'std::vector<int>' is not a structural "
  "type: its value cannot be reflected (use invoke<R> to get it by value)"));
static_assert (fails_with ([] { int x = 1; std::meta::invoke_reflect (^^id, x); },
  "reflect_object failed"));
// The callee's exceptions propagate.
consteval int
caught (int x)
{
  try { return std::meta::invoke<int> (^^thrower, x); }
  catch (int e) { return -e; }
}
static_assert (caught (0) == 0 && caught (4) == -5);
static_assert (fails_with ([] { std::meta::invoke<int> (^^meta_thrower, 1); },
  "from the callee"));
// A callee that is not constant.
constexpr int bad = std::meta::invoke<int> (^^runtime_only, 1);	// expected-error {{call to non-'constexpr' function}}
// An uncaught exception of invoke.
constexpr int bad2 = std::meta::invoke<long> (^^square, 1);	// expected-error {{uncaught exception}}
