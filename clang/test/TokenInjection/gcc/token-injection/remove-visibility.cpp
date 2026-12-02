// Converted from gcc/testsuite/g++.dg/token-injection/remove-visibility.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// std::meta::remove takes effect at once: later queries in the same evaluation (members_of, a qualified reflection) and in later consteval blocks see the member gone; unqualified names in the class body no longer find it, and a member of a base class it hid is found again.  is_open is true for a class being defined (also in a nested class and at the closing brace), false once it is complete, and for a function only while its body can still be set (a member whose in-class body is not parsed yet, not a function that is merely declared).

#include <meta>
#include <string_view>

using namespace std::meta;

consteval bool has_member (info cls, std::string_view n)
{
  for (info m : members_of (cls, access_context::unchecked ()))
    if (has_identifier (m) && identifier_of (m) == n)
      return true;
  return false;
}

struct B { int x; static constexpr int k = 1; };

consteval int count (info cls)
{
  return members_of (cls, access_context::unchecked ()).size ();
}

struct D : B
{
  int x;
  int y;
  static constexpr int k = 2;
  void fn ();
  static_assert (is_open (^^D));
  static_assert (k == 2);
  consteval {
    // In the same evaluation.
    if (!has_member (^^D, "x"))
      throw 1;
    int before = count (^^D);
    remove (^^D::x);
    if (has_member (^^D, "x") || count (^^D) != before - 1)
      throw 2;
    remove (^^D::k);
    if (has_member (^^D, "k"))
      throw 3;
    // The other members are still there.
    if (!has_member (^^D, "y") || !has_member (^^D, "fn"))
      throw 4;
  }
  // Later: the base members are found again.
  static_assert (!has_member (^^D, "x"));
  static_assert (parent_of (^^x) == ^^B);
  static_assert (k == 1);
  static_assert (parent_of (^^D::x) == ^^B);
  static_assert (is_open (^^fn));

  struct In
  {
    static_assert (is_open (^^D) && is_open (^^In));
  };
};

static_assert (!is_open (^^D));
static_assert (!is_open (^^D::In));
static_assert (!is_open (^^B));
static_assert (!is_open (^^int));
static_assert (!is_open (^^D::fn));

void declared ();
void defined () { }
void deleted () = delete;
static_assert (!is_open (^^declared));
static_assert (!is_open (^^defined));
static_assert (!is_open (^^deleted));

struct E
{
  void body () { }
  // The body of a member function is parsed at the closing brace.
  static_assert (is_open (^^body));
};
static_assert (!is_open (^^E::body));

// A reflection formed before the removal still reflects the member (the
// queries that do not need the class work); only using it is an error
// (remove-use-neg.C).
struct F
{
  int m;
  static constexpr info rm = ^^m;
  consteval { remove (^^F::m); }
};
static_assert (!has_member (^^F, "m"));
static_assert (has_member (^^F, "rm"));
static_assert (identifier_of (F::rm) == "m");
static_assert (parent_of (F::rm) == ^^F);
static_assert (is_nonstatic_data_member (F::rm));
static_assert (!is_open (F::rm));
