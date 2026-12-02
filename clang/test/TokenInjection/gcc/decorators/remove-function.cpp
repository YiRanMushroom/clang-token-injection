// Converted from gcc/testsuite/g++.dg/decorators/remove-function.C by dg2lit.py
// DG2LIT-MANUAL: dg-final scan-assembler-not (dump/assembler scan)
// DG2LIT-MANUAL: dg-final scan-assembler (dump/assembler scan)
// REQUIRES: token-injection-run
// RUN: %clangxx -std=c++26 -freflection -ftoken-injection -fmetaclass -ftoken-reflections -Wall -Wextra %s -o %t
// RUN: %t
// std::meta::remove of a namespace-scope function by its own decorators at
// its first declaration: "change the signature" = remove (f) + define_outside
// (new declaration).  The new function may have the same name and a
// different or the same signature; the old body tokens (taken with
// function_body_of before the removal) are reused; overload resolution
// afterwards sees only the new function, and nothing of the old one is
// emitted.

#include <meta>

using namespace std::meta;

// int f (int) -> long f (long), same body.
consteval decorator_result widen (info f)
{
  token_sequence body = body_tokens_of (function_body_of (f));
  remove (f);
  return define_outside (^^{ long \id (identifier_of (f)) (long x) \tokens (body) });
}

@widen int twice (int x) { return 2 * x; }

static_assert (type_of (^^twice) == ^^long (long));
static_assert (members_of (^^::, access_context::unchecked ()).size () > 0);

// The same signature: a new function with the old name and type, with a
// new body that wraps the old one.
consteval decorator_result plus_one (info f)
{
  token_sequence body = body_tokens_of (function_body_of (f));
  remove (f);
  return define_outside (^^{
      int \id (identifier_of (f)) (int x)
      {
	auto old = [&] (int x) -> int \tokens (body);
	return old (x) + 1;
      }
    });
}

@plus_one int sq (int x) { return x * x; }

// Overloads: only the declared overload is replaced; resolution sees the
// other one and the new one.
int over (double) { return 10; }
@widen int over (int x) { return 20 + x; }

// A declaration (no body): removed and replaced by another declaration;
// the definition below defines the new function.
consteval decorator_result to_long (info f)
{
  remove (f);
  return define_outside (^^{ long \id (identifier_of (f)) (long); });
}

@to_long int decl_only (int);
long decl_only (long x) { return x - 1; }

// A function template (decorator before the template-head).
consteval decorator_result two_params (info f)
{
  remove (f);
  return define_outside (^^{
      template <class T, class U> T \id (identifier_of (f)) (T a, U b)
      { return a + b; }
    });
}

@two_params template <class T> T add (T a) { return a; }

// The same name after the removal declares a new entity, not a
// redeclaration of the removed one: a different return type is fine.
consteval decorator_result drop (info f)
{
  remove (f);
  return keep ();
}

@drop int gone (int x) { return x; }
long gone (int x) { return x + 100; }

@drop void never ();	// declared and removed: nothing to link

// No warnings for what is removed (unused static, no return, unused
// parameter); a constexpr function without return is not an error.
@drop static int s_gone (int x) { x = 1; }
@drop inline int i_gone (int) { }
@drop constexpr int c_gone () { }
@drop auto a_gone () { return 1; }
long a_gone () { return 2; }

namespace ns
{
  @widen int nsf (int x) { return x + 3; }
}

extern "C" {
  @drop int c_func (int x) { return x; }
}
extern "C" int c_func (int x, int y) { return x * y; }

int main ()
{
  long l = twice (1L << 40);
  if (l != 1L << 41)
    return 1;
  if (sq (3) != 10)
    return 2;
  if (over (1L) != 21 || over (1.0) != 10)
    return 3;
  if (decl_only (5L) != 4)
    return 4;
  if (add (1, 2.5) != 3)
    return 5;
  if (gone (1) != 101)
    return 6;
  if (ns::nsf (1L << 40) != (1L << 40) + 3)
    return 7;
  if (c_func (3, 4) != 12 || a_gone () != 2)
    return 8;
}

// Nothing of the removed functions is emitted.
// dg2lit: was { dg-final { scan-assembler-not "_Z5twicei\\M" } }
// dg2lit: was { dg-final { scan-assembler-not "_Z4overi\\M" } }
// dg2lit: was { dg-final { scan-assembler "_Z5twicel\\M" } }
// dg2lit: was { dg-final { scan-assembler "_Z2sqi\\M" } }
