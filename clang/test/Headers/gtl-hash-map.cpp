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

// Heterogeneous lookup: gtl::hash of a text key is transparent, so find("x")
// and the other lookups make no std::string; a key of another type has only
// the key overloads.
template <class H> concept transparent = requires { typename H::is_transparent; };
static_assert (transparent<gtl::hash<std::string>> && !transparent<gtl::hash<int>>);
consteval bool
heterogeneous ()
{
  gtl::hash_map<std::string, int> m { { "a", 1 }, { "bb", 2 } };
  std::string_view v = "bb";
  bool ok = m.find ("a")->second == 1 && m.contains (v) && m.count ("zz") == 0
	    && m.at ("bb") == 2 && m.equal_range ("a").first->second == 1;
  ok = ok && m.erase ("a") == 1 && !m.contains ("a");
  const auto &c = m;
  return ok && c.at (v) == 2 && m.erase (m.begin ()) == m.end () && m.empty ();
}
static_assert (heterogeneous ());
// try_emplace, insert_or_assign and operator[] take the key as const & and
// &&; insert_or_assign assigns an existing key's value.
consteval bool
key_overloads ()
{
  gtl::hash_map<std::string, int> m;
  const std::string k = "k";
  m[k] = 1;
  m[std::string ("j")] = 2;
  auto [i1, n1] = m.try_emplace (k, 5);
  auto [i2, n2] = m.insert_or_assign (std::string ("j"), 7);
  auto [i3, n3] = m.insert_or_assign ("n", 9);
  return !n1 && i1->second == 1 && !n2 && i2->second == 7 && n3
	 && m.at ("n") == 9 && m.size () == 3;
}
static_assert (key_overloads ());
