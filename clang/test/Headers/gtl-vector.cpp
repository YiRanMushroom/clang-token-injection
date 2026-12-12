// <gtl/vector> (recon/spec/behavior.md 17.6): gtl::vector<T> is a vector on
// <gtl/raw> memory for the types gtl::raw::load/store accept and
// std::vector<T> for every other T; gtl::members_of and the other queries
// return gtl::vector<std::meta::info>, filled by gtl::raw::gather.
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Wall -Xclang -verify %s -fexperimental-new-constant-interpreter

#include <gtl/vector>
#include <string>

using std::meta::info;
static_assert(!std::is_same_v<gtl::vector<int>, std::vector<int>>);
static_assert(!std::is_same_v<gtl::vector<info>, std::vector<info>>);
static_assert(std::is_same_v<gtl::vector<std::string>, std::vector<std::string>>);

enum class E { x, y };
template <class T, int N> struct Tpl {};
void g(int p, char q);
struct [[=1]] A {};
struct B : A { int i; static int s; void f(); };
constexpr auto ctx = std::meta::access_context::unchecked();
static_assert(gtl::members_of(^^B, ctx) == std::meta::members_of(^^B, ctx));
static_assert(gtl::bases_of(^^B, ctx) == std::meta::bases_of(^^B, ctx));
static_assert(gtl::static_data_members_of(^^B, ctx) == std::meta::static_data_members_of(^^B, ctx));
static_assert(gtl::nonstatic_data_members_of(^^B, ctx) == std::meta::nonstatic_data_members_of(^^B, ctx));
static_assert(gtl::enumerators_of(^^E) == std::meta::enumerators_of(^^E));
static_assert(gtl::parameters_of(^^g) == std::meta::parameters_of(^^g));
static_assert(gtl::template_arguments_of(^^Tpl<int, 3>) == std::meta::template_arguments_of(^^Tpl<int, 3>));
static_assert(gtl::annotations_of(^^A).size() == 1);
static_assert(gtl::annotations_of_with_type(^^A, ^^int).size() == 1);
static_assert(gtl::annotations_of_with_type(^^A, ^^char).size() == 0);

// A list longer than the first room the gather tries.
struct Many { int a, b, c, d, e, f, g, h, i, j, k; };
static_assert(gtl::nonstatic_data_members_of(^^Many, ctx).size() == 11);
static_assert(gtl::nonstatic_data_members_of(^^Many, ctx)[10] == (^^Many::k));

// The example of the specification.
struct S { int a; void f(); private: int b; public: static int c; };
consteval std::size_t count_public(info cls) {
  gtl::vector<info> ms = gtl::members_of(cls, ctx);
  std::size_t n = 0;
  for (info m : ms)
    if (is_public(m)) ++n;
  return n;
}
static_assert(count_public(^^S) >= 3);

// std::vector's interface, on scalars and reflections.
consteval bool ints() {
  gtl::vector<int> v = {3, 1, 2};
  v.push_back(-4);
  v.emplace_back(5);
  if (v.size() != 5 || v[0] != 3 || v.back() != 5 || v.front() != 3 || v.at(3) != -4)
    return false;
  v[1] = 10;
  v.insert(v.begin() + 1, 7);
  v.erase(v.begin());
  if (!(v == gtl::vector<int>{7, 10, 2, -4, 5})) return false;
  int sum = 0;
  for (int x : v) sum += x;
  if (sum != 20) return false;
  gtl::vector<int> w = v;
  w.pop_back();
  w.resize(6, 9);
  std::vector<int> s = w;
  gtl::vector<int> back(s);
  v.clear();
  return v.empty() && s.size() == 6 && s[5] == 9 && back == w && w.end() - w.begin() == 6;
}
static_assert(ints());

consteval bool others() {
  gtl::vector<E> es = {E::y, E::x};
  gtl::vector<double> ds = {1.5, -2.25};
  gtl::vector<bool> bs = {true, false, true};
  gtl::vector<char> cs(3, 'z');
  gtl::vector<info> is = {^^int, ^^E, ^^B::i};
  is.push_back(info());
  return es[0] == E::y && ds[1] == -2.25 && bs[2] && !bs[1] && cs[2] == 'z' &&
         is[1] == (^^E) && is[2] == (^^B::i) && is[3] == info() && is.size() == 4;
}
static_assert(others());

// Trivially copyable classes of raw-storable members are raw-backed too.
struct Pair { info r; int n; };
static_assert(!std::is_same_v<gtl::vector<Pair>, std::vector<Pair>>);
consteval bool pairs() {
  gtl::vector<Pair> v;
  v.push_back({^^int, 1});
  v.push_back({^^E, 2});
  v.insert(v.begin(), Pair{^^B, 0});
  // Elements are values: the non-const [] gives a proxy that converts.
  Pair p = v[2], f = v[0];
  return v.size() == 3 && f.r == (^^B) && p.r == (^^E) && p.n == 2;
}
static_assert(pairs());

// Memory a gtl::vector still holds at the end of an evaluation is an error:
// it cannot be a constexpr variable's value.
constexpr gtl::vector<int> kept = {1}; // expected-error {{constexpr variable 'kept' must be initialized by a constant expression}} expected-note {{allocation performed here was not deallocated}}
