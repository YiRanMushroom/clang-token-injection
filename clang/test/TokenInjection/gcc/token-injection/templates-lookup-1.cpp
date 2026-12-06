// Converted from gcc/testsuite/g++.dg/token-injection/templates-lookup-1.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// Macros in templates (spec 3.7): in a deferred region, unqualified and
// namespace-qualified names are looked up as of the point where the region
// starts (the template definition); argument-dependent lookup is done at the
// instantiation. t.m! finds the friend macro of P in step 2.

#include <meta>
using seq = std::meta::token_sequence;
namespace pm { consteval seq m(seq, seq a) { return ^^{ (\(a)) }; } }
struct P { friend consteval m!(this auto&&, ...) = pm::m; };
consteval seq id(seq, seq a) { return ^^{ (\(a)) }; } consteval id!(...) = id;

// A declaration after the template is not seen (it would be a better
// match).
int g(long) { return 1; }
template <class T> int f(T t) { return t.m!(g(0)); }
int g(int) { return 2; }

// Argument-dependent lookup at the instantiation finds a function declared
// after the template, for an argument of a dependent class type.
namespace N { struct S {}; }
template <class T> int adl(T t) { return id!(h(t)); }
namespace N { int h(S) { return 3; } }

// Namespace-qualified names too.
namespace Q { int q(long) { return 4; } }
template <class T> int fq() { return id!(Q::q(0)); }
namespace Q { int q(int) { return 5; } }

// An entity declared before the template and redeclared (here: defined)
// after it is seen.
int r(int);
template <class T> int fr() { return id!(r(0)); }
int r(int x) { return 6 + x; }

// A using-declaration after the template is not seen.
namespace U { int u(int) { return 7; } }
int u(long) { return 8; }
template <class T> int fu() { return id!(u(0)); }
using U::u;

// Nor a using-directive.
namespace V { int v(int) { return 9; } }
int v(long) { return 10; }
template <class T> int fv() { return id!(v(0)); }
using namespace V;

// A hidden friend that a declaration after the template makes visible is
// not seen.
struct F { friend int w(int) { return 11; } };
int w(long) { return 12; }
template <class T> int fw() { return id!(w(0)); }
int w(int);

// The rest of the block after the call is looked up the same way, also
// without a macro in it.
int z(long) { return 13; }
template <class T> int fz() { int k = id!(0); return k + z(0); }
int z(int) { return 100; }

// Builtins are declared before everything.
template <class T> int fb() { return id!(__builtin_abs(-16)); }

// A friend of a class template specialization made at the instantiation
// is found by argument-dependent lookup.
template <class> struct G { friend int gf(G) { return 17; } };
template <class T> int fg(T t) { return id!(gf(t)); }

// Locals before the call are seen; a name the region declares too.
template <class T> int fl() { int a = 14; id!(0); int b = a; return b; }

int main() {
  if (f(P{}) != 1) return 1;
  if (adl(N::S{}) != 3) return 2;
  if (fq<int>() != 4) return 3;
  if (fr<int>() != 6) return 4;
  if (fu<int>() != 8) return 5;
  if (fv<int>() != 10) return 6;
  if (fw<int>() != 12) return 7;
  if (fz<int>() != 13) return 8;
  if (fl<int>() != 14) return 9;
  if (fb<int>() != 16) return 11;
  if (fg(G<int>{}) != 17) return 12;
  // Outside of the templates everything is seen.
  if (g(0) != 2 || Q::q(0) != 5 || u(0) != 7 || v(0) != 9 || w(0) != 11)
    return 10;
  return 0;
}
