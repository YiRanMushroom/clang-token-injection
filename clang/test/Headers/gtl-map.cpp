// <gtl/map> is installed with the compiler: found with no -I.
// Mirrors the GCC fork's g++.dg/token-injection/gtl-map.C.
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Wall -Werror %s
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Wall -Werror %s -fexperimental-new-constant-interpreter

#include <meta>
#include <gtl/map>

consteval int
f ()
{
  gtl::map<int, int> m { { 3, 30 }, { 1, 10 } };
  m[2] = 20;
  int prev = 0, sum = 0;
  for (auto [k, v] : m)
    {
      if (k <= prev)
	return -1;
      prev = k;
      sum += v;
    }
  return sum + m.lower_bound (2)->second;
}
static_assert (f () == 80);

// Heterogeneous lookup with a transparent Compare (std::less<>); without one
// a std::string_view finds nothing to call.
template <class M>
concept finds_view = requires (M m, std::string_view v) { m.find (v); };
static_assert (!finds_view<gtl::map<std::string, int>>
	       && finds_view<gtl::map<std::string, int, std::less<>>>);
consteval bool
heterogeneous ()
{
  gtl::map<std::string, int, std::less<>> m { { "b", 2 }, { "a", 1 } };
  std::string_view a = "a";
  bool ok = m.find (a)->second == 1 && m.contains ("b") && m.at ("b") == 2
	    && m.lower_bound ("aa")->first == "b"
	    && m.upper_bound (a)->first == "b" && m.count ("c") == 0
	    && m.equal_range (a).first->second == 1;
  ok = ok && m.erase (a) == 1 && m.size () == 1;
  std::string z = "z";
  m[z] = 3;
  m[std::string ("y")] = 4;
  auto r = m.insert_or_assign (z, 5);
  return ok && !r.second && m.at ("z") == 5 && m.begin ()->first == "b";
}
static_assert (heterogeneous ());
