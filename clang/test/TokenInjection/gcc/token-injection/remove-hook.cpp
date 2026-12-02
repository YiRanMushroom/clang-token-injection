// Converted from gcc/testsuite/g++.dg/token-injection/remove-hook.C by dg2lit.py
// REQUIRES: token-injection-run
// RUN: %clangxx -std=c++26 -freflection -ftoken-injection -fmetaclass %s -o %t
// RUN: %t
// std::meta::remove from an on_class_completing metafunction (the class is still being defined at its closing brace): the "replace a member" idiom, remove + add_members, here changing the type of a data member and the signature of a member function; a later metafunction sees the replacement.

#include <meta>
#include <string_view>

using namespace std::meta;

consteval info find (info cls, std::string_view n)
{
  for (info m : members_of (cls, access_context::unchecked ()))
    if (has_identifier (m) && identifier_of (m) == n)
      return m;
  return info ();
}

struct widen_tag { };

consteval decorator_result widen_all (info cls)
{
  token_sequence ts;
  for (info m : nonstatic_data_members_of (cls, access_context::unchecked ()))
    if (!annotations_of_with_type (m, ^^widen_tag).empty ())
      {
	remove (m);
	ts += ^^{ long long \id (identifier_of (m)) = 0; };
      }
  return add_members (ts);
}

consteval decorator_result widen (info m)
{
  annotate (m, reflect_constant (widen_tag {}));
  return on_class_completing (^^widen_all);
}

consteval decorator_result take_long_now (info cls)
{
  remove (find (cls, "set"));
  return add_members (^^{ void set (long v) { w = v; } });
}

consteval decorator_result take_long (info)
{
  return on_class_completing (^^take_long_now);
}

consteval decorator_result check_now (info cls)
{
  // Runs after widen_all and take_long_now (member order).
  if (type_of (find (cls, "w")) != ^^long long
      || type_of (parameters_of (find (cls, "set"))[0]) != ^^long)
    throw 1;
  return keep ();
}

consteval decorator_result check (info)
{
  return on_class_completing (^^check_now);
}

struct W
{
  @widen int w = 3;
  int other = 1;
  @take_long void set (int v) { w = v; }
  @check void z () { }
};

static_assert (type_of (^^W::w) == ^^long long);
static_assert (sizeof (W) == 2 * sizeof (long long));

int main ()
{
  W x;
  x.set (1L << 40);
  if (x.w != 1LL << 40 || x.other != 1)
    return 1;
}
