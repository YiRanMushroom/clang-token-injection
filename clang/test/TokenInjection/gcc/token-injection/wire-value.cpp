// Converted from gcc/testsuite/g++.dg/token-injection/wire-value.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// std::meta::wire_value<T> (token): the inverse of wire_token for a wire
// type, the value of a value token for an arithmetic type; diagnostics for
// a token that is not a value token, a value of another wire type (another
// qualified name, or other element types) and a value of another
// arithmetic type.

#include <gtl/wire>

struct A { int a; std::string s; TIN_WIRE ((A), a, s) };
namespace other { struct A { int a; std::string s; TIN_WIRE ((other, A), a, s) }; }
// The same qualified name with other element types.
struct fake_A
{
  long a;
  std::string s;
  static constexpr const char *wire_name = "A";
  static constexpr unsigned long long wire_check
    = gtl::native::wire::check<std::tuple<long, std::string>> ("A");
  constexpr std::tuple<long, std::string> to_wire () const { return { a, s }; }
  static constexpr fake_A from_wire (long a, std::string s) { return { a, s }; }
};

using std::meta::wire_value;
using std::meta::wire_token;

static_assert (wire_value<A> (wire_token (A { 3, "three" })).s == "three");
static_assert (wire_value<int> (^^{ \(std::meta::reflect_constant (7)) }[0]) == 7);
static_assert (std::meta::is_value_token (wire_token (A { 1, "" })));

template <class T>
consteval std::string
error_of (std::meta::token t)
{
  try { (void) wire_value<T> (t); }
  catch (const std::meta::exception &e) { return e.what (); }
  return "no error";
}

static_assert (error_of<A> (^^{ x }[0])
	       == "std::meta::wire_value<A>: 'x' is not a value token");
static_assert (error_of<int> (^^{ x }[0])
	       == "std::meta::wire_value<int>: 'x' is not a value token");
// A constant is an entity token: no value of a wire type.
static_assert (error_of<A> (^^{ \(std::meta::reflect_constant (1)) }[0])
	       .ends_with ("' is not a value token"));
static_assert (error_of<A> (wire_token (other::A { 1, "" }))
	       == "wire: A: the other side sent other::A, a different entity "
		  "(the qualified names differ)");
static_assert (error_of<A> (wire_token (fake_A { 1, "" })).starts_with (
		 "wire: A: check value "));
static_assert (error_of<A> (wire_token (fake_A { 1, "" })).ends_with (
		 " (the element types differ)"));
static_assert (error_of<int> (^^{ \(std::meta::reflect_constant (2.5)) }[0])
	       == "std::meta::wire_value<int>: a value of type int expected, a "
		  "value of type double received");

// Uncaught, it is an error at the evaluation.
// clang: an uncaught std::meta::exception is the error of the constant
// expression (the initializer of the constexpr variable); its message is a
// note.
constexpr int bad = wire_value<int> (^^{ y }[0]); // expected-error {{must be initialized by a constant expression}} expected-note@*:* {{'y' is not a value token}}
// dg2lit: was { dg-prune-output "non-constant condition|in 'constexpr' expansion" }
