// <gtl/vector> (recon/spec/behavior.md 17.6): a vector of reflections the
// compiler keeps.
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Wall -Werror %s
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Wall -Werror %s -fno-experimental-new-constant-interpreter -DCLASSIC

#include <gtl/vector>

using std::meta::info;
static_assert(std::is_same_v<gtl::vector<int>, std::vector<int>>);
static_assert(!std::is_same_v<gtl::vector<info>, std::vector<info>>);

// The example of the specification.
struct S { int a; void f(); private: int b; public: static int c; };
consteval std::size_t count_public(info cls) {
  gtl::vector<info> ms = gtl::members_of(cls, std::meta::access_context::unchecked());
  std::size_t n = 0;
  for (info m : ms)
    if (is_public(m)) ++n;
  return n;
}
#ifdef CLASSIC
// The classic evaluator cannot run std::meta::members_of (it writes into the
// vector's buffer); gtl::members_of it can.
static_assert(count_public(^^S) >= 3);
static_assert(gtl::nonstatic_data_members_of(^^S, std::meta::access_context::unchecked()).size() == 2);
#else
static_assert(count_public(^^S) ==
              [] consteval {
                std::size_t n = 0;
                for (info m : members_of(^^S, std::meta::access_context::unchecked()))
                  if (is_public(m)) ++n;
                return n;
              }());
#endif

#ifndef CLASSIC
// The same reflections as the std::meta queries.
enum class E { x, y, z };
template <class T, int N> struct Tpl {};
void g(int p, char q);
consteval bool same_as_std() {
  auto ctx = std::meta::access_context::unchecked();
  return gtl::members_of(^^S, ctx) == members_of(^^S, ctx) &&
         gtl::nonstatic_data_members_of(^^S, ctx) == nonstatic_data_members_of(^^S, ctx) &&
         gtl::static_data_members_of(^^S, ctx) == static_data_members_of(^^S, ctx) &&
         gtl::enumerators_of(^^E) == enumerators_of(^^E) &&
         gtl::template_arguments_of(^^Tpl<int, 3>) == template_arguments_of(^^Tpl<int, 3>) &&
         gtl::parameters_of(^^g) == parameters_of(^^g) &&
         gtl::bases_of(^^S, ctx).empty() && gtl::annotations_of(^^S).empty();
}
static_assert(same_as_std());
#endif

consteval bool operations() {
  gtl::vector<info> v;
  if (!v.empty() || v.size() != 0) return false;
  v.push_back(^^int);
  v.emplace_back(^^char);
  v.insert(v.begin(), ^^long);
  if (v.size() != 3 || v[0] != ^^long || v[1] != ^^int || v.back() != ^^char || v.at(2) != ^^char)
    return false;
  v.erase(v.begin() + 1);
  if (v != gtl::vector<info>{^^long, ^^char}) return false;
  v[0] = ^^short;
  v.pop_back();
  if (v.size() != 1 || v.front() != ^^short) return false;
  v.resize(3, ^^bool);
  if (v != gtl::vector<info>{^^short, ^^bool, ^^bool}) return false;
  v.insert(v.end(), {^^int, ^^int});
  v.erase(v.begin(), v.begin() + 3);
  if (v != gtl::vector<info>{^^int, ^^int}) return false;
  v.resize(1);
  v.clear();
  return v.empty();
}
static_assert(operations());

// Conversions to and from std::vector<info>; a range.
consteval bool conversions() {
  std::vector<info> s = {^^int, ^^char};
  gtl::vector<info> v = s;
  std::vector<info> back = v;
  gtl::vector<info> r(std::views::reverse(s));
  return back == s && r == gtl::vector<info>{^^char, ^^int} &&
         std::ranges::find(v, ^^char) != v.end() &&
         std::ranges::distance(v) == 2;
}
static_assert(conversions());

consteval std::size_t n_fields() {
  return std::define_static_array(
             gtl::nonstatic_data_members_of(^^S, std::meta::access_context::unchecked()))
      .size();
}
static_assert(n_fields() == 2);
