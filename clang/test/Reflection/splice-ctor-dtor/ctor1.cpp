// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -fsplice-ctor-dtor -fexperimental-new-constant-interpreter %s -o %t
// RUN: %t
//
// Ported from GCC g++.dg/splice-ctor-dtor/ctor1.C (X5, T7-X5); the dg- directives are replaced by
// Clang's diagnostics, which are on the lines of GCC's.

// X5: [:ctor:](args) is a prvalue made by exactly that constructor.

#include <meta>
using namespace std::meta;

struct S
{
  int a, b, which;
  S () : a (0), b (0), which (0) {}
  S (int a, int b = 7) : a (a), b (b), which (1) {}
  S (double d) : a (d * 2), b (0), which (2) {}
  explicit S (int a, int b, int c) : a (a), b (b + c), which (3) {}
  S (const S &) = delete;
private:
  S (const char *) : a (-1), b (-1), which (4) {}
};

// The non-template constructor of CLS whose parameter types are TYPES.
consteval info
ctor (info cls, std::initializer_list<info> types)
{
  for (info m : members_of (cls, access_context::unchecked ()))
    if (is_constructor (m) && !is_template (m))
      {
	auto ps = parameters_of (m);
	if (ps.size () != types.size ())
	  continue;
	bool ok = true;
	for (std::size_t i = 0; i < ps.size (); ++i)
	  if (type_of (ps[i]) != types.begin ()[i])
	    ok = false;
	if (ok)
	  return m;
      }
  return info ();
}

constexpr info c0 = ctor (^^S, {});
constexpr info c_ii = ctor (^^S, {^^int, ^^int});
constexpr info c_d = ctor (^^S, {^^double});
constexpr info c_iii = ctor (^^S, {^^int, ^^int, ^^int});
constexpr info c_str = ctor (^^S, {^^const char *});

int take (S s) { return s.a + s.b; }
S ret () { return [:c_ii:](10, 20); }
S ret_explicit () { return [:c_iii:](1, 2, 3); }

int
main ()
{
  // Initializer forms; the copy constructor is deleted, so these rely on
  // guaranteed elision.
  S x = [:c_ii:](1, 2);
  if (x.a != 1 || x.b != 2 || x.which != 1)
    __builtin_abort ();
  auto y = [:c_ii:](3, 4);
  if (y.a != 3 || y.b != 4)
    __builtin_abort ();
  S z ([:c_ii:](5, 6));
  if (z.a != 5 || z.b != 6)
    __builtin_abort ();
  S w { [:c_ii:](5, 6) };
  if (w.a != 5)
    __builtin_abort ();
  S *p = new S ([:c_ii:](8, 9));
  if (p->a != 8 || p->b != 9)
    __builtin_abort ();
  delete p;
  static_assert (std::same_as<decltype ([:c_ii:](1, 2)), S>);
  static_assert (std::same_as<decltype (([:c_ii:](1, 2))), S>);

  // Default constructor, default argument.
  S d = [:c0:]();
  if (d.which != 0)
    __builtin_abort ();
  S e = [:c_ii:](42);
  if (e.a != 42 || e.b != 7 || e.which != 1)
    __builtin_abort ();

  // No overload resolution: the int argument is converted to double.
  S f = [:c_d:](3);
  if (f.which != 2 || f.a != 6)
    __builtin_abort ();
  // ... and the double ones to int.
  S g = [:c_ii:](2.5, 3.5);
  if (g.which != 1 || g.a != 2 || g.b != 3)
    __builtin_abort ();

  // Explicit constructor, also in copy-initialization and return.
  S h = [:c_iii:](1, 2, 3);
  if (h.which != 3 || h.b != 5)
    __builtin_abort ();
  if (ret_explicit ().which != 3)
    __builtin_abort ();

  // Access is not checked.
  S i = [:c_str:]("");
  if (i.which != 4)
    __builtin_abort ();

  // Temporaries, arguments, return.
  if ([:c_ii:](1, 2).b != 2)
    __builtin_abort ();
  if (take ([:c_ii:](20, 22)) != 42)
    __builtin_abort ();
  if (ret ().a != 10)
    __builtin_abort ();
  const S &r = [:c_ii:](11, 12);
  if (r.b != 12)
    __builtin_abort ();
  int n = ([:c_ii:](1, 2).a + [:c_d:](1.5).a) * 2;
  if (n != 8)
    __builtin_abort ();

  // Braces: list-initialization with that constructor (see brace1.C).
  S j = [:c_ii:]{1, 2};
  if (j.a != 1 || j.b != 2 || j.which != 1)
    __builtin_abort ();
  S k = [:c0:]{};
  if (k.which != 0)
    __builtin_abort ();
  if ([:c_ii:]{4}.b != 7)
    __builtin_abort ();
}
