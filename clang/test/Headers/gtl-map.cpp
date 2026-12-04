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
