// Converted from gcc/testsuite/g++.dg/token-injection/wire-compile-time.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// Wire types at compile time (<gtl/wire>, <meta>):
// std::meta::__wire_encode / __wire_decode round trip (wire format 2: the
// check value, the qualified name, the elements), make_wire generates what
// TIN_WIRE writes (the same check value), mismatches throw, and
// \(std::meta::wire_token (v)) is a value token that is the value where it
// is injected.
// The native half is the CTest structured_wire of
// contrib/token-injection/example.

#include <gtl/wire>

struct inner { int a; std::string s; TIN_WIRE ((inner), a, s) };
struct shape
{
  std::string name;
  int n;
  gtl::native::wire::info type;
  std::vector<int> v;
  inner in;
  std::vector<inner> ins;
  double w;
  bool ok;
  TIN_WIRE ((shape), name, n, type, v, in, ins, w, ok)
};
// Generated from the reflection: the same members, the same check value.
struct generated
{
  std::string name;
  int n;
  inner in;
  consteval { std::meta::queue_injection (gtl::native::wire::make_wire (^^generated)); }
};
// The check value of TIN_WIRE ((generated), name, n, in).
static_assert (generated::wire_check
	       == gtl::native::wire::check<std::tuple<std::string, int, inner>> (
		    "generated"));
static_assert (std::string_view (generated::wire_name) == "generated");
static_assert (shape::wire_check != inner::wire_check);
// Another qualified name or element type: another check value; the member
// names do not count, a leading :: and white space do not either.
namespace other_ns { struct inner { int a; std::string s; TIN_WIRE ((other_ns, inner), a, s) }; }
struct other_type { long a; std::string s; TIN_WIRE ((other_type), a, s) };
struct other_name { int b; std::string t; TIN_WIRE ((other_name), b, t) };
static_assert (other_ns::inner::wire_check != inner::wire_check
	       && other_type::wire_check != inner::wire_check);
static_assert (gtl::native::wire::check<std::tuple<int, std::string>> ("inner")
	       == inner::wire_check
	       && gtl::native::wire::check<std::tuple<int, std::string>> (
		    ":: inner") == inner::wire_check);
static_assert (std::string_view (other_ns::inner::wire_name) == "other_ns::inner");

consteval bool
round_trip ()
{
  shape s { "box", 3, ^^int, { 1, 2, 3 }, { 7, "seven" },
	    { { 1, "a" }, { 2, "bb" } }, 2.5, true };
  shape t = std::meta::__wire_decode<shape> (std::meta::__wire_encode (s));
  shape e { "", 0, ^^void, {}, { 0, "" }, {}, 0.0, false };
  shape f = std::meta::__wire_decode<shape> (std::meta::__wire_encode (e));
  generated g { "gen", 5, { 1, "x" } };
  generated h
    = std::meta::__wire_decode<generated> (std::meta::__wire_encode (g));
  return (t.name == "box" && t.n == 3 && (t.type == ^^int) && t.v.size () == 3
	  && t.v[2] == 3 && t.in.s == "seven" && t.ins[1].s == "bb"
	  && t.w == 2.5 && t.ok
	  && f.v.empty () && f.ins.empty () && (f.type == ^^void)
	  && h.name == "gen" && h.in.s == "x");
}
static_assert (round_trip ());

// Mismatches.
template <class To, class From>
consteval std::string
decode_error (From v)
{
  try { (void) std::meta::__wire_decode<To> (std::meta::__wire_encode (v)); }
  catch (const std::meta::exception &e) { return e.what (); }
  return "no error";
}
struct unchecked_int
{
  int a;
  int b;
  static constexpr unsigned long long wire_check = 0;
  constexpr std::tuple<int, int> to_wire () const { return { a, b }; }
  static constexpr unchecked_int from_wire (int a, int b) { return { a, b }; }
};
struct unchecked_str
{
  std::string a;
  int b;
  static constexpr unsigned long long wire_check = 0;
  constexpr std::tuple<std::string, int> to_wire () const { return { a, b }; }
  static constexpr unchecked_str from_wire (std::string a, int b)
  { return { a, b }; }
};
struct unchecked_one
{
  int a;
  static constexpr unsigned long long wire_check = 0;
  constexpr std::tuple<int> to_wire () const { return { a }; }
  static constexpr unchecked_one from_wire (int a) { return { a }; }
};
static_assert (decode_error<inner> (other_ns::inner { 1, "x" })
	       == "wire: inner: the other side sent other_ns::inner, a "
		  "different entity (the qualified names differ)");
// The same name with other element types.
struct fake_inner
{
  long a;
  std::string s;
  static constexpr const char *wire_name = "inner";
  static constexpr unsigned long long wire_check
    = gtl::native::wire::check<std::tuple<long, std::string>> ("inner");
  constexpr std::tuple<long, std::string> to_wire () const { return { a, s }; }
  static constexpr fake_inner from_wire (long a, std::string s)
  { return { a, s }; }
};
static_assert (decode_error<inner> (fake_inner { 1, "x" }).starts_with (
		 "wire: inner: check value "));
static_assert (decode_error<inner> (fake_inner { 1, "x" }).ends_with (
		 " (the element types differ)"));
static_assert (decode_error<unchecked_int> (unchecked_one { 1 })
	       == "wire: unchecked_int: 4 elements expected (the check value, "
		  "the name and 2 members), 3 received");
// A list of format 1 (no name after the check value) is rejected.
consteval std::string
format1_error ()
{
  using namespace std::meta;
  try
    {
      (void) __wire_decode<unchecked_one> (reflect_constant_array (
	std::vector<info> { reflect_constant (0ull), reflect_constant (1ll) }));
    }
  catch (const exception &e) { return e.what (); }
  return "no error";
}
static_assert (format1_error ()
	       == "wire: unchecked_one: the list has no qualified name after the "
		  "check value: it was made by an older <gtl/wire> (wire format "
		  "1, table version 3); rebuild the native library with the "
		  "current headers");
static_assert (decode_error<unchecked_int> (unchecked_str { "x", 1 })
	       == "wire: unchecked_int: element 1: a signed integer expected, "
		  "a string received");
// Unchecked on one side only: decoded.
static_assert (decode_error<unchecked_str> (inner { 1, "x" })
	       == "wire: unchecked_str: element 1: a string expected, a signed "
		  "integer received");

// std::meta::wire_token (v): a value token; injected, it is the value.
// \(s) itself is an error: \( ) takes no values.
consteval
{
  shape s { "tok", 4, ^^char, { 9 }, { 1, "one" }, {}, 0.5, false };
  std::meta::queue_injection (^^{ consteval shape from_token () { return \(std::meta::wire_token (s)); } });
}
static_assert (from_token ().name == "tok" && from_token ().v[0] == 9
	       && (from_token ().type == ^^char) && from_token ().in.s == "one");
