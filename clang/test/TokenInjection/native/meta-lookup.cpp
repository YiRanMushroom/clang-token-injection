// recon/spec/behavior.md 4.4: lookup, depends_on, error_in_file,
// error_at(info) and note_at(info) in std::meta.

// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection \
// RUN:   -fsyntax-only -Xclang -verify -MD -MF main.d main.cpp
// RUN: FileCheck %s --check-prefix=DEP < main.d
// DEP: schema.db
// DEP: data{{[/\]}}extra.txt

//--- schema.db
table row {
  id int
  name strng
}
//--- data/extra.txt
x
//--- main.cpp
#include <meta>
#include <string_view>
#include <vector>

namespace app {
struct Config {};
namespace inner { int value; }
consteval {
  static_assert(std::meta::lookup(^^app, "Config") == ^^Config);
  static_assert(std::meta::lookup(^^inner, "Config") == ^^Config); // enclosing
}
} // namespace app

static_assert(std::meta::lookup(^^::, "Nope") == std::meta::info{});
static_assert(std::meta::lookup(^^::, "app::inner::value") == ^^app::inner::value);
static_assert(std::meta::lookup(^^::, "::app::Config") == ^^app::Config);
static_assert(std::meta::lookup(^^::, "std::vector") == ^^std::vector);
static_assert(std::meta::lookup(^^::, "app::Nope") == std::meta::info{});

void f(int);
void f(double);
consteval bool overloaded() {
  try { (void)std::meta::lookup(^^::, "f"); } catch (std::meta::exception &) { return true; }
  return false;
}
static_assert(overloaded());

consteval {
  std::meta::depends_on("schema.db");
  std::meta::depends_on("data/extra.txt");
}

// It returns the path recorded, made absolute (relative to this file's
// directory, the dots removed).
consteval bool absolute() {
  std::string_view P = std::meta::depends_on("data/../data/extra.txt");
  return (P.starts_with("/") || P.find(":\\") == 1 || P.find(":/") == 1) &&
         (P.ends_with("/data/extra.txt") || P.ends_with("\\data\\extra.txt")) &&
         P.find("..") == P.npos;
}
static_assert(absolute());

consteval {
  std::meta::error_in_file("schema.db", 3, 8, "unknown type 'strng'");
}
// expected-error@schema.db:3 {{unknown type 'strng'}}

// A name looked up in a class is in its definition: a specialization not
// instantiated yet is instantiated; a class with no definition has no members.
template <class T, int N> struct Sized { static constexpr int n = N; };
static_assert(std::meta::lookup(^^Sized<int, 3>, "T") == ^^int);
static_assert(std::meta::lookup(^^Sized<int, 4>, "n") != std::meta::info{});
struct Later;
static_assert(std::meta::lookup(^^Later, "Later") == ^^Later);

struct Bad {}; // expected-error {{Bad is bad}}
consteval { std::meta::error_at(^^Bad, "Bad is bad"); }
struct Why {}; // expected-note {{Bad is declared without members}}
consteval { std::meta::note_at(^^Why, "Bad is declared without members"); }
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support \
// RUN:   -fsyntax-only -Xclang -verify -MD -MF main.d main.cpp
// RUN: FileCheck %s --check-prefix=DEP < main.d
