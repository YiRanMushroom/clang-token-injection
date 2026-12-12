// <gtl/vector> (recon/spec/behavior.md 17.6): gtl::vector<T> is
// std::vector<T> for every T, and gtl::members_of and the other queries are
// the std::meta functions.
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Wall -Werror %s

#include <gtl/vector>

using std::meta::info;
static_assert(std::is_same_v<gtl::vector<int>, std::vector<int>>);
static_assert(std::is_same_v<gtl::vector<info>, std::vector<info>>);

enum class E { x, y };
template <class T, int N> struct Tpl {};
void g(int p, char q);
struct [[=1]] A {};
struct B : A {};
constexpr auto ctx = std::meta::access_context::unchecked();
static_assert(gtl::members_of(^^B, ctx) == std::meta::members_of(^^B, ctx));
static_assert(gtl::bases_of(^^B, ctx) == std::meta::bases_of(^^B, ctx));
static_assert(gtl::static_data_members_of(^^B, ctx) == std::meta::static_data_members_of(^^B, ctx));
static_assert(gtl::nonstatic_data_members_of(^^B, ctx) == std::meta::nonstatic_data_members_of(^^B, ctx));
static_assert(gtl::enumerators_of(^^E) == std::meta::enumerators_of(^^E));
static_assert(gtl::parameters_of(^^g) == std::meta::parameters_of(^^g));
static_assert(gtl::template_arguments_of(^^Tpl<int, 3>) == std::meta::template_arguments_of(^^Tpl<int, 3>));
static_assert(gtl::annotations_of(^^A).size() == 1);

// The example of the specification.
struct S { int a; void f(); private: int b; public: static int c; };
consteval std::size_t count_public(info cls) {
  gtl::vector<info> ms = gtl::members_of(cls, std::meta::access_context::unchecked());
  std::size_t n = 0;
  for (info m : ms)
    if (is_public(m)) ++n;
  return n;
}
static_assert(count_public(^^S) >= 3);
