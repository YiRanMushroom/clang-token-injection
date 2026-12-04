// <gtl/hash_map> is installed with the compiler: found with no -I.
// Mirrors the GCC fork's g++.dg/token-injection/gtl-hash-map.C.
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Wall -Werror %s
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Wall -Werror %s -fexperimental-new-constant-interpreter

#include <meta>
#include <string_view>
#include <gtl/hash_map>

consteval int
f ()
{
  gtl::hash_map<std::string_view, int> m;
  m["one"] = 1;
  m["two"] = 2;
  m.insert ({ "three", 3 });
  m.erase ("one");
  gtl::hash_map<std::meta::info, int> r { { ^^int, 4 } };
  return m.at ("two") + m["three"] + r[^^int] + (m.contains ("one") ? 100 : 0)
	 + int (gtl::hash_combine (gtl::hash_code (1), gtl::hash<int>{} (2)) != 0);
}
static_assert (f () == 10);
