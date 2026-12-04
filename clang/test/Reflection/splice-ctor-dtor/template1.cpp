// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -fsplice-ctor-dtor -fexperimental-new-constant-interpreter %s -o %t
// RUN: %t
//
// Ported from GCC g++.dg/splice-ctor-dtor/template1.C (X5, T7-X5); the dg- directives are replaced by
// Clang's diagnostics, which are on the lines of GCC's.

// X5: dependent splices that turn out to be constructors or destructors.

#include <meta>
#include <new>
using namespace std::meta;

int dtors;

struct S
{
  int a, b;
  constexpr S (int a, int b = 3) : a (a), b (b) {}
  template <typename U> constexpr S (U, U, U) : a (sizeof (U)), b (0) {}
  S (const S &) = delete;
  constexpr ~S () { if (!std::is_constant_evaluated ()) ++dtors; }
};
int plain (int a, int b) { return a - b; }

consteval info
ctor (info cls)
{
  for (info m : members_of (cls, access_context::unchecked ()))
    if (is_constructor (m) && !is_template (m) && !is_deleted (m))
      return m;
  return info ();
}
consteval info
ctor_template (info cls)
{
  for (info m : members_of (cls, access_context::unchecked ()))
    if (is_constructor_template (m))
      return m;
  return info ();
}

consteval info
dtor (info cls)
{
  for (info m : members_of (cls, access_context::unchecked ()))
    if (is_destructor (m))
      return m;
  return info ();
}

// Splice depending on a constant template parameter.
template <info R, typename... Ts>
constexpr auto
call (Ts... ts)
{
  return [:R:](ts...);
}

// Splice depending on a type parameter; non-dependent arguments.
template <typename T>
constexpr T
make ()
{
  T t = [:ctor (^^T):](1, 2);
  return [:ctor (^^T):](t.a + [:ctor (^^T):](10).b);
}

// Non-dependent splice, dependent arguments.
template <typename T>
constexpr int
nondep (T t)
{
  return [:ctor (^^S):](t, t).b + [:ctor (^^S):]{t}.b;
}

// Non-dependent everything, inside a template.
template <typename T>
constexpr int
nondep2 ()
{
  S s = [:ctor (^^S):](5);
  return s.a + [:ctor (^^S):](1, 2).b;
}

// Constructor templates.
template <info R, typename T>
constexpr int
tmpl (T t)
{
  return [:R:](t, t, t).a + template [:R:]<char>(t, t, t).a;
}

// Destructors.
template <info R, typename T>
void
destroy (T *p)
{
  p->[:R:]();
  (*p).[:R:]();
}
template <typename T>
void
destroy2 (T *p)
{
  p->[:dtor (^^T):]();
}
template <typename T>
void
destroy3 (S *p, T)
{
  p->[:^^S::~S:]();
}

static_assert (call<ctor (^^S), int, int> (1, 2).b == 2);
static_assert (call<ctor (^^S), int> (1).b == 3);
static_assert (make<S> ().a == 4);
static_assert (nondep (6) == 9);
static_assert (nondep2<int> () == 7);
static_assert (tmpl<ctor_template (^^S)> (1L) == sizeof (long) + 1);

int
main ()
{
  // The same template serves functions and constructors.
  if (call<^^plain> (5, 3) != 2)
    __builtin_abort ();
  S s = call<ctor (^^S)> (4, 5);
  if (s.a != 4 || s.b != 5)
    __builtin_abort ();
  if (make<S> ().b != 3 || nondep ('a') != 'a' + 3 || nondep2<char> () != 7)
    __builtin_abort ();
  if (tmpl<ctor_template (^^S)> (short (1)) != sizeof (short) + 1)
    __builtin_abort ();

  alignas (S) unsigned char buf[sizeof (S)];
  S *p = new (buf) S (1);
  dtors = 0;
  destroy<^^S::~S> (p);
  if (dtors != 2)
    __builtin_abort ();
  destroy2 (p);
  destroy3 (p, 0);
  if (dtors != 4)
    __builtin_abort ();
}
