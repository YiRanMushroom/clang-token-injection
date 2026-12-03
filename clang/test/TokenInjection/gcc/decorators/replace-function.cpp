// Converted from gcc/testsuite/g++.dg/decorators/replace-function.C by dg2lit.py
// DG2LIT-MANUAL: dg-final scan-assembler-not (dump/assembler scan)
// DG2LIT-MANUAL: dg-final scan-assembler (dump/assembler scan)
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections -Wall -Wextra %s -o %t
// RUN: %t
// "Change a function's signature": the function's own decorator returns
// std::meta::replace with the new declaration.  The new function may have
// the same name and a different or the same signature; the old body tokens
// (function_body_of, noted before the decorators run) are reused; the old
// body is not parsed and nothing of the old function is emitted; overload
// resolution afterwards sees only the new function.  discard keeps the
// function's processing and then unbinds its name.

#include <meta>

using namespace std::meta;

// int f (int) -> long f (long), same body.
consteval decorator_result widen (info f)
{
  token_sequence body = body_tokens_of (function_body_of (f));
  return replace (^^{ long \id (identifier_of (f)) (long x) \tokens (body) });
}

@widen int twice (int x) { return 2 * x; }

static_assert (type_of (^^twice) == ^^long (long));

// The same signature: a new function with the old name and type, with a
// new body that wraps the old one.
consteval decorator_result plus_one (info f)
{
  token_sequence body = body_tokens_of (function_body_of (f));
  return replace (^^{
      int \id (identifier_of (f)) (int x)
      {
	auto old = [&] (int x) -> int \tokens (body);
	return old (x) + 1;
      }
    });
}

@plus_one int sq (int x) { return x * x; }

// Overloads: only the decorated overload is replaced.
int over (double) { return 10; }
@widen int over (int x) { return 20 + x; }

// A declaration (no body): replaced by another declaration; the
// definition below defines the new function.
consteval decorator_result to_long (info f)
{
  return replace (^^{ long \id (identifier_of (f)) (long); });
}

@to_long int decl_only (int);
long decl_only (long x) { return x - 1; }

// A function template (decorator before the template-head).
consteval decorator_result two_params (info f)
{
  return replace (^^{
      template <class T, class U> T \id (identifier_of (f)) (T a, U b)
      { return a + b; }
    });
}

@two_params template <class T> T add (T a) { return a; }

// The old body is never parsed.
consteval decorator_result stub (info f)
{
  return replace (^^{ int \id (identifier_of (f)) () { return 42; } });
}
@stub int broken () { this does not compile; }

namespace ns
{
  @widen int nsf (int x) { return x + 3; }
}

// discard: an inline function processed as usual, then unbound; a new
// function of the same name and signature may follow.
consteval decorator_result drop (info)
{
  return discard ();
}
@drop inline int gone (int x) { return x; }
long gone (int x) { return x + 100; }
@drop void never ();	// declared and unbound: nothing to link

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
  if (broken () != 42)
    return 8;
}

// Nothing of the replaced functions is emitted.
// dg2lit: was { dg-final { scan-assembler-not "_Z5twicei\\M" } }
// dg2lit: was { dg-final { scan-assembler-not "_Z4overi\\M" } }
// dg2lit: was { dg-final { scan-assembler "_Z5twicel\\M" } }
// dg2lit: was { dg-final { scan-assembler "_Z2sqi\\M" } }
