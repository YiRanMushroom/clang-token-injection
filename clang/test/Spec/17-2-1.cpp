// recon/spec/behavior.md 17.2, examples 1 to 4, and 17.3, example 1:
// <gtl/reflect> and <gtl/text>.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

#include <optional>
#include <string_view>
#include <vector>
#include <gtl/reflect>
struct P { int x; private: double y; static int s; };
static_assert(gtl::fields_of(^^P).size() == 2);   // non-static data members, any access, declaration order

// It can drive `template for` directly.
consteval int count() {
  int n = 0;
  template for (constexpr std::meta::info m : gtl::fields_of(^^P))
    n += is_nonstatic_data_member(m);
  return n;
}
static_assert(count() == 2);
static_assert(identifier_of(gtl::fields_of(^^P)[0]) == "x" && identifier_of(gtl::fields_of(^^P)[1]) == "y");

static_assert(gtl::is_specialization_of(^^std::optional<int>, ^^std::optional));
static_assert(gtl::is_specialization_of(^^const std::vector<int>&, ^^std::vector));   // aliases, cv, references removed
static_assert(!gtl::is_specialization_of(^^int, ^^std::optional));

struct rename_as { std::string_view name; };
struct U { [[=rename_as{"full_name"}]] int name; int age; };
static_assert(gtl::annotation_of<rename_as>(gtl::fields_of(^^U)[0])->name == "full_name");
static_assert(!gtl::annotation_of<rename_as>(gtl::fields_of(^^U)[1]));

template <class T> struct Box {};
static_assert(gtl::decl_name(^^Box<int>) == "Box");
static_assert(gtl::decl_name(^^P) == "P");

#include <gtl/text>
static_assert(gtl::to_string(-42) == "-42");
static_assert(gtl::to_string(2.5) == "2.5");                 // as std::to_chars: shortest form that reads back
static_assert(gtl::to_string(0x1p60) == "1152921504606846976"); // a whole number in fixed form: exact digits
static_assert(gtl::cat("line ", 7, ": ", std::string_view("bad")) == "line 7: bad");
static_assert(std::same_as<decltype(gtl::cat("a", 'b', 1)), std::string>);
