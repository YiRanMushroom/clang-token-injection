// Converted from gcc/testsuite/g++.dg/token-injection/remove-visibility.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// When the changes of a member's own decorators are visible.  std::meta::replace takes effect at the member's declaration: the rest of the class body (members_of, a qualified reflection, unqualified names) sees the new member.  std::meta::discard takes effect after the class is complete and its queued work has run: in the class body the member is still there; afterwards its name is unbound, and a member of a base class it hid is found again.  is_open is true for a class being defined (also in a nested class and at the closing brace), false once it is complete, and for a function only while its body can still be set (a member whose in-class body is not parsed yet, not a function that is merely declared).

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

consteval decorator_result to_long (info m)
{ return replace (^^{ long \id (identifier_of (m)); }); }
consteval decorator_result dis (info) { return discard (); }

struct D : B
{
  @to_long int x;
  int y;
  @dis static constexpr int k = 2;
  void fn ();
  static_assert (is_open (^^D));
  // The replacement, at once.
  static_assert (type_of (^^x) == ^^long);
  static_assert (type_of (^^D::x) == ^^long);
  static_assert (parent_of (^^x) == ^^D);
  // The discarded member, still there in the class body.
  static_assert (k == 2);
  static_assert (has_member (^^D, "k"));
  static_assert (is_open (^^fn));

  struct In
  {
    static_assert (is_open (^^D) && is_open (^^In));
  };
};

// After completion: the discarded member's name is unbound; the base
// member it hid is found again.  members_of of the complete class no longer
// lists it (adversarial round 1, rule 13; it is still in the layout).
static_assert (!has_member (^^D, "k"));
static_assert (D::k == 1);
static_assert (parent_of (^^D::k) == ^^B);
static_assert (type_of (^^D::x) == ^^long);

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

// A reflection formed before the discard still reflects the member (it
// still exists: adversarial round 1, rule 13; remove-use-neg.C).  A
// non-static data member cannot be discarded (rule 7): a static one here.
struct F
{
  @dis static int m;
  static constexpr info rm = ^^m;
};
static_assert (has_member (^^F, "rm"));
static_assert (identifier_of (F::rm) == "m");
static_assert (parent_of (F::rm) == ^^F);
static_assert (is_static_member (F::rm));
static_assert (!is_open (F::rm));
