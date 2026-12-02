// Converted from gcc/testsuite/g++.dg/token-injection/remove-template.C by dg2lit.py
// REQUIRES: token-injection-run
// RUN: %clangxx -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// std::meta::remove in a consteval block of a class template runs per specialization, when it is instantiated: it removes the members of that specialization declared before the block; each specialization decides for itself; a removed member can be declared again with queue_injection.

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

template <class T>
struct Box
{
  T v;
  int extra;
  int get () const { return extra; }
  template <class U> static U conv (U u) { return u; }
  consteval {
    static_assert (is_open (^^Box));
    if (^^T == ^^int)
      {
	remove (^^extra);
	remove (find (^^Box, "get"));
	remove (find (^^Box, "conv"));
	queue_injection (^^{ long get () const { return 7; } });
      }
  }
};

static_assert (sizeof (Box<int>) == sizeof (int));
static_assert (sizeof (Box<long>) == 2 * sizeof (long));
static_assert (find (^^Box<int>, "extra") == info ());
static_assert (find (^^Box<long>, "extra") != info ());
static_assert (find (^^Box<int>, "conv") == info ());
static_assert (find (^^Box<long>, "conv") != info ());
static_assert (return_type_of (find (^^Box<int>, "get")) == ^^long);
static_assert (return_type_of (find (^^Box<long>, "get")) == ^^int);
static_assert (!is_open (^^Box<int>));

// The members to remove computed from the template argument.
template <class Keep>
struct Fields
{
  int a;
  int b;
  int c;
  consteval {
    for (info m : nonstatic_data_members_of (^^Fields,
					     access_context::unchecked ()))
      if (identifier_of (m) != identifier_of (^^Keep))
	remove (m);
  }
};
struct a { };
struct c { };
static_assert (nonstatic_data_members_of (^^Fields<a>,
					  access_context::unchecked ()).size ()
	       == 1);
static_assert (sizeof (Fields<c>) == sizeof (int));

int main ()
{
  Box<int> bi { 3 };
  Box<long> bl { 3, 4 };
  if (bi.get () != 7 || bl.get () != 4 || bl.conv (5) != 5)
    return 1;
  Fields<c> f { 9 };
  if (f.c != 9)
    return 2;
}
