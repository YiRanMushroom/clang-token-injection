// Converted from gcc/testsuite/g++.dg/token-injection/remove-members.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// std::meta::replace of each kind of member, by the member's own decorator at its declaration (the class is being defined): non-static and static data members, member functions with and without a body, one overload of several, constructors, the destructor, operators, conversion functions, virtual functions, aliases, nested classes, member function templates, member class templates, alias templates and static data member templates.  The replaced declaration takes no part in layout, overload resolution or the generation of special members; the tokens declare the new member of the same name and kind.  (Removing a member of a class from a consteval block or a class decorator is no longer possible: only the member's own decorators change it.)

#include <meta>

using namespace std::meta;

// @rep<"text">-like decorators, one per case: each replaces the decorated
// member by the tokens it returns.
consteval decorator_result to_long (info m)
{ return replace (^^{ long \id (identifier_of (m)) = 5; }); }
consteval decorator_result to_static_long (info m)
{ return replace (^^{ static constexpr long \id (identifier_of (m)) = 6; }); }
consteval decorator_result to_g (info m)
{ return replace (^^{ int g (int x) { return x + 10; } }); }
consteval decorator_result to_f (info)
{ return replace (^^{ int f () const { return 4; } }); }
consteval decorator_result to_T (info)
{ return replace (^^{ using T = long; }); }
consteval decorator_result to_N (info)
{ return replace (^^{ struct N { long z; }; }); }
consteval decorator_result to_tf (info)
{ return replace (^^{ template <class U> U tf (U u) { return u + 1; } }); }
consteval decorator_result to_NT (info)
{ return replace (^^{ template <class U> struct NT { U u; }; }); }
consteval decorator_result to_AT (info)
{ return replace (^^{ template <class U> using AT = const U *; }); }
consteval decorator_result to_vt (info)
{ return replace (^^{ template <class U> static constexpr U vt = U (7); }); }
consteval decorator_result to_conv (info)
{ return replace (^^{ explicit operator bool () const { return true; } }); }
consteval decorator_result nonvirtual (info)
{ return replace (^^{ void v () { } }); }

struct S
{
  @to_long int a;
  @to_static_long static int s;
  @to_f void f () { a = 1; }
  @to_g int g (int x) { return x; }
  int g (long x) { return 2; }
  @to_T using T = int;
  @to_N struct N { int z; };
  @to_tf template <class U> U tf (U u) { return u; }
  @to_NT template <class U> struct NT { };
  @to_AT template <class U> using AT = U *;
  @to_vt template <class U> static constexpr U vt = U ();
  @to_conv operator bool () const;
  @nonvirtual virtual void v ();
};

static_assert (sizeof (S) == sizeof (long));
static_assert (!is_polymorphic_type (^^S));
static_assert (type_of (^^S::a) == ^^long);
static_assert (S::s == 6);
static_assert (dealias (^^S::T) == ^^long);
static_assert (sizeof (S::N) == sizeof (long));
static_assert (sizeof (S::NT<char>) == 1);
static_assert (dealias (^^S::AT<int>) == ^^const int *);
static_assert (S::vt<int> == 7);
static_assert (!__is_convertible (S, bool));

// A user-declared copy constructor replaced by a constructor from int: the
// implicit copy constructor comes back (no default constructor: a
// constructor is still declared).
consteval decorator_result from_int (info)
{ return replace (^^{ C (int x) : v (x) { } }); }
struct C
{
  int v;
  @from_int C (const C &);
};
static_assert (is_trivially_copyable_type (^^C));
static_assert (!is_default_constructible_type (^^C));
static_assert (is_constructible_type (^^C, {^^int}));

// The destructor replaced by a defaulted one: trivial again.
consteval decorator_result defaulted (info)
{ return replace (^^{ ~D () = default; }); }
struct D
{
  int v;
  @defaulted ~D () { }
};
static_assert (is_trivially_destructible_type (^^D));

// The copy assignment operator replaced by a deleted one.
consteval decorator_result deleted (info)
{ return replace (^^{ E &operator= (const E &) = delete; }); }
struct E
{
  @deleted E &operator= (const E &);
};
static_assert (!is_copy_assignable_type (^^E));

// Overload resolution: the replaced overload is not a candidate.
consteval decorator_result take_ptr (info)
{ return replace (^^{ int h (const char *) { return 3; } }); }
struct P
{
  @take_ptr int h (int) { return 1; }
  int h (long) { return 2; }
};

// A replaced static data member is not initialized.
int inits;
int init () { return ++inits; }
consteval decorator_result constant_init (info)
{ return replace (^^{ static inline int s = 9; }); }
struct SI
{
  @constant_init static inline int s = init ();
  int k;
};

int main ()
{
  if (inits != 0 || SI::s != 9)
    return 4;
  S s1 { 3 };
  S s2 = s1;
  s2 = s1;
  if (s2.a != 3 || s2.g (1) != 11 || s2.g (1L) != 2 || s2.f () != 4
      || s2.tf (1) != 2 || !bool (s2))
    return 1;
  C c (5);
  C c2 = c;
  if (c2.v != 5)
    return 2;
  if (P ().h (1) != 2 || P ().h ("") != 3)
    return 3;
}
