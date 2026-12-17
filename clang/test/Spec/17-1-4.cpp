// recon/spec/behavior.md 17.1, example 4: gtl::literal_value<T> gives the value of a literal token, or throws.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <gtl/tokens>
#include <string>
using namespace std::meta;

static_assert(gtl::literal_value<int>(^^{ 0x10 }[0]) == 16);
static_assert(gtl::literal_value<double>(^^{ 3.5 }[0]) == 3.5);
static_assert(gtl::literal_value<std::string>(^^{ "a\n" }[0]) == "a\n");
constexpr int e1 = gtl::literal_value<int>(^^{ x }[0]);             // expected-error {{constexpr variable 'e1' must be initialized by a constant expression}} expected-note@*:* {{uncaught exception of type 'std::meta::exception': 'the token is not an integer, floating, character or boolean literal'}}
constexpr char e2 = gtl::literal_value<char>(^^{ 300 }[0]);         // expected-error {{constexpr variable 'e2' must be initialized by a constant expression}} expected-note@*:* {{uncaught exception of type 'std::meta::exception': 'cannot convert the literal to 'char': its value does not fit'}}

// The errors are exceptions: they can be caught.
consteval bool throws_not_a_literal() {
  try { (void)gtl::literal_value<int>(^^{ x }[0]); } catch (...) { return true; }
  return false;
}
consteval bool throws_does_not_fit() {
  try { (void)gtl::literal_value<char>(^^{ 300 }[0]); } catch (...) { return true; }
  return false;
}
static_assert(throws_not_a_literal() && throws_does_not_fit());
