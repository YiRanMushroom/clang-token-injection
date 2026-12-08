// <gtl/reflect> (recon/spec/behavior.md 17.2): reflection helpers.
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Wall -Werror %s
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Wall -Werror %s -fexperimental-new-constant-interpreter

#include <optional>
#include <string_view>
#include <vector>
#include <gtl/reflect>

struct P { int x; private: [[maybe_unused]] double y; static int s; };
static_assert(gtl::fields_of(^^P).size() == 2);
static_assert(std::meta::identifier_of(gtl::fields_of(^^P)[1]) == "y");

consteval int count_fields() {
  int n = 0;
  template for (constexpr std::meta::info m : gtl::fields_of(^^P))
    n += std::meta::is_nonstatic_data_member(m);
  return n;
}
static_assert(count_fields() == 2);

static_assert(gtl::is_specialization_of(^^std::optional<int>, ^^std::optional));
static_assert(gtl::is_specialization_of(^^const std::vector<int>&, ^^std::vector));
static_assert(!gtl::is_specialization_of(^^int, ^^std::optional));
using OptAlias = std::optional<long>;
static_assert(gtl::is_specialization_of(^^OptAlias, ^^std::optional));

struct rename_as { std::string_view name; };
struct U { [[=rename_as{"full_name"}]] int name; int age; };
static_assert(gtl::annotation_of<rename_as>(gtl::fields_of(^^U)[0])->name == "full_name");
static_assert(!gtl::annotation_of<rename_as>(gtl::fields_of(^^U)[1]));
struct V { [[=rename_as{"a"}, =rename_as{"b"}]] int m; };
static_assert(gtl::annotation_of<rename_as>(gtl::fields_of(^^V)[0])->name == "b");   // the last

template <class T> struct Box {};
static_assert(gtl::decl_name(^^Box<int>) == "Box");
static_assert(gtl::decl_name(^^P) == "P");
