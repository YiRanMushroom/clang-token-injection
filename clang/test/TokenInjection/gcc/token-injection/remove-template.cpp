// Converted from gcc/testsuite/g++.dg/token-injection/remove-template.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Changing the members of a class template: a decorator before the template-head replaces the template (std::meta::replace); what differs per specialization is written in the replacement (here an explicit specialization declared after the new template).  (Before: std::meta::remove in a consteval block of the template, per specialization; refused now, since only a declaration's own decorators change it.  A member decorator of a class template runs per specialization and cannot replace the member: decorators/replace-neg.C.)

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

consteval decorator_result slim_for_int (info t)
{
  auto name = id (identifier_of (t));
  return replace (^^{
      template <class T>
      struct \(name)
      {
	T v;
	int extra;
	int get () const { return extra; }
	template <class U> static U conv (U u) { return u; }
      };
      template <>
      struct \(name)<int>
      {
	int v;
	long get () const { return 7; }
      };
    });
}

@slim_for_int template <class T> struct Box { T only; };

static_assert (sizeof (Box<int>) == sizeof (int));
static_assert (sizeof (Box<long>) == 2 * sizeof (long));
static_assert (find (^^Box<int>, "extra") == info ());
static_assert (find (^^Box<long>, "extra") != info ());
static_assert (find (^^Box<int>, "conv") == info ());
static_assert (find (^^Box<long>, "conv") != info ());
static_assert (return_type_of (find (^^Box<int>, "get")) == ^^long);
static_assert (return_type_of (find (^^Box<long>, "get")) == ^^int);
static_assert (find (^^Box<long>, "only") == info ());

int main ()
{
  Box<int> bi { 3 };
  Box<long> bl { 3, 4 };
  if (bi.get () != 7 || bl.get () != 4 || bl.conv (5) != 5)
    return 1;
}
