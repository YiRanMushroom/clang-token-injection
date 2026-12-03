// Converted from gcc/testsuite/g++.dg/decorators/explicit-spec-member.C by dg2lit.py
//
// KNOWN_ISSUES 520 (user decision): an explicit specialization of a member
// of a class template is an entity of its own, like an explicit
// specialization of a class or function template: the decorators written
// on the member in the class template do not run on it, also though
// declaring it instantiates the class.  They run on the other members of
// that specialization, and on the member of the other specializations.
// Its own decorators, written on the specialization, run.

#include <meta>

using namespace std::meta;

struct Log { };
consteval void rec(int n) { annotate(^^Log, reflect_constant(n), true); }
template <int N>
consteval decorator_result mark(info) { rec(N); return keep(); }
consteval int count(int n, int) {
  int k = 0;
  auto v = annotations_of(^^Log);
  for (unsigned i = 0; i < v.size(); ++i)
    k += extract<int>(constant_of(v[i])) == n;
  return k;
}
consteval decorator_result body42(info f) { set_body(f, ^^{ { return 42; } }); return keep(); }

// A member function.
template <class T> struct S {
  @mark<1> int m() { return 1; }
  @mark<2> int other() { return 2; }
  @body42 int b() { return 0; }
};
template <> int S<char>::m() { return 10; }	// instantiates S<char>
static_assert(count(1, __LINE__) == 0 && count(2, __LINE__) == 1);
template <> int S<char>::b() { return 11; }	// set_body does not reach it
S<int> si;
static_assert(count(1, __LINE__) == 1 && count(2, __LINE__) == 2);

// A static data member.
template <class T> struct V {
  @mark<3> static int sm;
  @mark<4> static int sn;
};
template <class T> int V<T>::sm = 1;
template <class T> int V<T>::sn = 1;
template <> int V<char>::sm = 5;
static_assert(count(3, __LINE__) == 0 && count(4, __LINE__) == 1);

// Its own decorators run.
template <class T> struct W { @mark<5> int m() { return 1; } };
template <> @mark<6> int W<char>::m() { return 6; }
static_assert(count(5, __LINE__) == 0 && count(6, __LINE__) == 1);

int main() {
  S<char> sc;
  if (sc.m() != 10 || sc.other() != 2 || sc.b() != 11 || si.b() != 42
      || si.m() != 1 || V<char>::sm != 5 || W<char>().m() != 6)
    __builtin_abort ();
}

// RUN lines at the end: the test depends on its line numbers
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
