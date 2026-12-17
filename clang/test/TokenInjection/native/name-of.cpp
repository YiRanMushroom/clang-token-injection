// recon/spec/behavior.md 4.2, 17: native_name_of gives the name a type is known
// under in native code: its own fully qualified name beginning with ::, or
// the one wire_as gave it. A type that does not cross is an error
// (std::meta::exception): a pointer, a reference, a class with a member that
// does not cross, a class without wire<T>.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

#include <meta>
#include <string>
#include <string_view>
#include <vector>

using namespace std::meta;

consteval decorator_result w(info c) { return wire_as(c, ""); }
consteval decorator_result w_lib(info c) { return wire_as(c, "lib::point"); }

namespace app {
@w struct plain { int a; };
@w_lib struct pt { double x, y; };
struct no_wire { int a; };
template <class T> struct tm { T v; };
} // namespace app

consteval bool fails(info r) {
  try {
    native_name_of(r);
  } catch (const exception &) {
    return true;
  }
  return false;
}

static_assert(native_name_of(^^app::plain) == "::app::plain");
static_assert(native_name_of(^^app::pt) == "::lib::point");
static_assert(native_name_of(^^int) == "int");
static_assert(native_name_of(^^std::vector<int>).starts_with("::std::vector<int"));

static_assert(fails(^^void *));
static_assert(fails(^^int &));
static_assert(fails(^^app::no_wire));
static_assert(fails(^^app::tm<int *>));
static_assert(fails(^^app::plain::a));
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s
