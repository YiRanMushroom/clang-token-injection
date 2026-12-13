// recon/spec/behavior.md 4.2, example 2: std::meta::wire_data.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <meta>
#include <string>
#include <string_view>
using namespace std::meta;
// expected-no-diagnostics

static_assert(sizeof(wire_data) == sizeof(void*));         // sizeof(wire_data) == sizeof(void*)
static_assert(alignof(wire_data) == alignof(void*));

consteval bool use() {
  wire_data a(42);                                         // one arithmetic value
  wire_data d(2.5);
  wire_data s(std::string_view("abc"));                    // one string
  wire_data parts[] = {a, s};
  wire_data l = wire_data::list(parts);                    // a list
  wire_data c = l;                                         // copying copies all of it
  return a.as<int>() == 42 && a.as<long>() == 42 && a.as<unsigned char>() == 42 && d.as<double>() == 2.5 &&
         s.as<std::string>() == "abc" && l.size() == 2 && l[0].as<int>() == 42 &&
         c[1].as<std::string>() == "abc";
}
static_assert(use());

// A wrong use throws std::meta::bad_wire.
template <class F> consteval bool throws(F f) {
  try { f(); } catch (const bad_wire &) { return true; }
  return false;
}
static_assert(throws([] { wire_data parts[] = {wire_data(1)}; wire_data::list(parts).as<int>(); }));   // as<T>() on a list
static_assert(throws([] { wire_data(std::string_view("x")).as<int>(); }));    // on a string for an arithmetic T
static_assert(throws([] { wire_data(300).as<unsigned char>(); }));            // a value T cannot represent
static_assert(throws([] { wire_data(2.5).as<int>(); }));
static_assert(throws([] { wire_data(1).size(); }));                           // size() on something that is not a list
static_assert(throws([] { wire_data(1)[0]; }));                               // [] on something that is not a list
static_assert(throws([] { wire_data parts[] = {wire_data(1)}; wire_data::list(parts)[1]; }));   // an index out of range
static_assert(!throws([] { wire_data(1).as<long long>(); }));
