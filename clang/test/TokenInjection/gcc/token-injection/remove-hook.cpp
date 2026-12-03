// Converted from gcc/testsuite/g++.dg/token-injection/remove-hook.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Changing a member's type or signature: the member's own decorator returns std::meta::replace (the old idiom, std::meta::remove + add_members from an on_class_completing metafunction, is refused: a hook only adds).  The hooks queued by the decorators that ran before the replacing one (nearer to the declaration) go to the new member; a later on_class_completing metafunction sees the replacement.  (A hook that tries to change a member: decorators/own-decorator-neg.C.)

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

consteval decorator_result widen (info m)
{
  return replace (^^{ long long \id (identifier_of (m)) = 0; });
}

consteval decorator_result take_long (info)
{
  return replace (^^{ void set (long v) { w = v; } });
}

int checked;

consteval decorator_result check_now (info cls)
{
  // Runs in the work queue, after the members were replaced.
  if (type_of (find (cls, "w")) != ^^long long
      || type_of (parameters_of (find (cls, "set"))[0]) != ^^long)
    throw 1;
  return add_members (^^{ static constexpr bool checked = true; });
}

consteval decorator_result check (info)
{
  return on_class_completing (^^check_now);
}

struct W
{
  @widen int w = 3;
  int other = 1;
  // check runs first (decorators apply from the nearest); its queued
  // metafunction goes to the replacement.
  @take_long @check void set (int v) { w = v; }
};

static_assert (type_of (^^W::w) == ^^long long);
static_assert (sizeof (W) == 2 * sizeof (long long));
static_assert (W::checked);

int main ()
{
  W x;
  x.set (1L << 40);
  if (x.w != 1LL << 40 || x.other != 1)
    return 1;
}
