// Converted from gcc/testsuite/g++.dg/token-injection/remove-members.C by dg2lit.py
// REQUIRES: token-injection-run
// RUN: %clangxx -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// std::meta::remove of each kind of member of a class that is being defined (from a consteval block in the class body): non-static and static data members, member functions with and without a body, constructors, the destructor, operators, conversion functions, typedefs, nested classes and enumerations (with their enumerators), member function templates, member class templates, alias templates and static data member templates.  A removed member takes no part in layout, overload resolution or the generation of special members; a later declaration of the same name replaces it.

#include <meta>

using namespace std::meta;

struct S
{
  int a;
  int b = 42;
  static int s;
  static constexpr int sc = 3;
  void f () { a = 1; }
  int g (int x = b) { return x; }
  int g (long x) { return 2; }
  using T = int;
  struct N { int z; };
  template <class U> U tf (U u) { return u; }
  template <class U> struct NT { };
  template <class U> using AT = U *;
  template <class U> static constexpr U vt = U ();
  enum E { e1, e2 };
  S (int);
  ~S ();
  operator bool () const;
  S &operator= (const S &);
  virtual void v ();

  consteval {
    remove (^^S::a);
    remove (^^S::b);
    remove (^^S::s);
    remove (^^S::sc);
    remove (^^S::f);
    remove (^^S::T);
    remove (^^S::N);
    remove (^^S::tf);
    remove (^^S::NT);
    remove (^^S::AT);
    remove (^^S::vt);
    remove (^^S::E);
    for (info m : members_of (^^S, access_context::unchecked ()))
      if (is_constructor (m) || is_destructor (m) || is_conversion_function (m)
	  || is_copy_assignment (m) || is_virtual (m)
	  || (is_function (m) && identifier_of (m) == "g"
	      && parameters_of (m).size () == 1
	      && type_of (parameters_of (m)[0]) == ^^int))
	remove (m);
  }
  consteval {
    // Only g (long) is left.
    if (members_of (^^S, access_context::unchecked ()).size () != 1)
      throw 1;
  }
  // Replacements.
  long a = 5;
  int g (int x) { return x + 10; }
};

static_assert (sizeof (S) == sizeof (long));
static_assert (!is_polymorphic_type (^^S));
static_assert (is_aggregate_type (^^S));  // no user-declared constructor left
static_assert (type_of (^^S::a) == ^^long);

// The replacement idiom with queue_injection: remove and declare again.
struct R
{
  int x;
  int y;
  consteval {
    remove (^^R::x);
    queue_injection (^^{ double x = 2.5; });
  }
};
static_assert (type_of (^^R::x) == ^^double);
static_assert (offset_of (^^R::y).bytes == 0);

// A user-declared copy constructor removed: the implicit ones come back,
// and the class has a default constructor again.
struct C
{
  int v;
  C (const C &);
  consteval { remove (members_of (^^C, access_context::unchecked ())[1]); }
};
static_assert (is_default_constructible_type (^^C));
static_assert (is_trivially_copyable_type (^^C));

// The destructor removed: trivial again.
struct D
{
  int v;
  ~D () { }
  consteval {
    for (info m : members_of (^^D, access_context::unchecked ()))
      if (is_destructor (m))
	remove (m);
  }
};
static_assert (is_trivially_destructible_type (^^D));

// A member of an enclosing class that is still being defined, from a
// nested class.
struct O
{
  int x;
  int y;
  struct I
  {
    consteval { remove (^^O::x); }
  };
};
static_assert (sizeof (O) == sizeof (int));

// Overload resolution: the removed overload is not a candidate.
struct P
{
  int h (int) { return 1; }
  int h (long) { return 2; }
  consteval {
    for (info m : members_of (^^P, access_context::unchecked ()))
      if (is_function (m) && type_of (parameters_of (m)[0]) == ^^int)
	remove (m);
  }
};

// A removed static data member is not initialized.
int inits;
int init () { return ++inits; }
struct SI
{
  static inline int s = init ();
  int k;
  consteval { remove (^^SI::s); }
};

int main ()
{
  if (inits != 0)
    return 4;
  S s1 { 3 };
  S s2 = s1;
  s2 = s1;
  if (s2.a != 3 || s2.g (1) != 11 || s2.g (1L) != 2)
    return 1;
  R r;
  if (r.x != 2.5)
    return 2;
  if (P ().h (1) != 2)
    return 3;
}
