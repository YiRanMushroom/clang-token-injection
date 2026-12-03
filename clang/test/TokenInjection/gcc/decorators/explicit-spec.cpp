// Converted from gcc/testsuite/g++.dg/decorators/explicit-spec.C by dg2lit.py
//
// An explicit (full) specialization of a decorated class, function or
// variable template is an entity of its own (user decision 续三十一): none
// of the primary template's decorators, metafunctions or hooks
// (on_instantiation, its members' decorators) run for it.  It may carry
// its own decorators, before or after `template <>', which run on it as on
// a class, function or variable that is not a template.  Explicit
// instantiation is unaffected (the primary's decorators run).  Each
// decorator and hook records its number on the class Log.

#include <meta>

using namespace std::meta;

struct Log { };
consteval void rec(int n) { annotate(^^Log, reflect_constant(n), true); }
template <int N>
consteval decorator_result mark(info) { rec(N); return keep(); }
template <int N>
consteval decorator_result hook(info) { rec(N); return keep(); }
template <int N>
consteval decorator_result inst(info) { return on_instantiation(^^hook<N>); }

// How often N was recorded (the second argument makes each call distinct).
consteval int count(int n, int) {
  int k = 0;
  auto v = annotations_of(^^Log);
  for (unsigned i = 0; i < v.size(); ++i)
    k += extract<int>(constant_of(v[i])) == n;
  return k;
}

// A class template decorated after its template-head.
template <class T> @mark<1> struct A { T t; };
template <> struct A<char> { int c; };
static_assert(sizeof(A<char>) == sizeof(int));
static_assert(count(1, __LINE__) == 0);
static_assert(sizeof(A<int>) == sizeof(int));
static_assert(count(1, __LINE__) == 1);
// Declared first, defined later.
template <> struct A<bool>;
template <> struct A<bool> { int b; };
static_assert(sizeof(A<bool>) == sizeof(int) && count(1, __LINE__) == 1);

// A class template with an on_instantiation hook (decorator before the
// template-head).
@inst<2> template <class T> struct B { T t; };
template <> struct B<char> { int c; };
static_assert(sizeof(B<char>) == sizeof(int));
static_assert(count(2, __LINE__) == 0);
static_assert(sizeof(B<int>) == sizeof(int));
static_assert(count(2, __LINE__) == 1);

// A class template with a decorated member: the members of an explicit
// specialization are its own.
template <class T> struct M { @mark<3> T x; };
template <> struct M<char> { char x; };
static_assert(sizeof(M<char>) == 1);
static_assert(count(3, __LINE__) == 0);
static_assert(sizeof(M<int>) == sizeof(int));
static_assert(count(3, __LINE__) == 1);

// A function template decorated after its template-head.
template <class T> @mark<4> int f(T) { return 1; }
template <> int f<char>(char) { return 2; }
int f1 = f('a');
static_assert(count(4, __LINE__) == 0);
int f2 = f(1);
static_assert(count(4, __LINE__) == 1);

// A function template decorated before its template-head: its decorators
// ran once, on the template.
@mark<5> template <class T> int g(T) { return 1; }
static_assert(count(5, __LINE__) == 1);
template <> int g<char>(char) { return 2; }
int g1 = g('a');
static_assert(count(5, __LINE__) == 1);

// A variable template decorated after its template-head.
template <class T> @mark<6> constexpr int vt = 1;
template <> constexpr int vt<char> = 2;
static_assert(vt<char> == 2);
static_assert(count(6, __LINE__) == 0);

// A member function template decorated after its template-head.
template <class T> struct Q {
  template <class U> @mark<7> int h(U) { return 1; }
};
template <> template <> int Q<int>::h<char>(char) { return 2; }
int q1 = Q<int>().h('a');
static_assert(count(7, __LINE__) == 0);
int q2 = Q<int>().h(1);
static_assert(count(7, __LINE__) == 1);

// Explicit specializations with their own decorators: after
// `template <>'...
template <> @mark<10> struct A<long> { @mark<11> long l; };
static_assert(count(10, __LINE__) == 1 && count(11, __LINE__) == 1);
static_assert(count(1, __LINE__) == 1);
template <> @mark<12> int f<long>(long) { return 3; }
template <> @mark<13> int f<short>(short);
template <> @mark<14> constexpr int vt<long> = 3;
static_assert(count(12, __LINE__) == 1 && count(13, __LINE__) == 1
	      && count(14, __LINE__) == 1);
static_assert(count(4, __LINE__) == 1 && count(6, __LINE__) == 0);
// ... and before it.
@mark<15> template <> struct A<short> { short s; };
@mark<16> template <> int f<unsigned>(unsigned) { return 4; }
@mark<17> template <> constexpr int vt<short> = 4;
static_assert(count(15, __LINE__) == 1 && count(16, __LINE__) == 1
	      && count(17, __LINE__) == 1);
// Two of them, in the order written.
template <> @mark<18> @mark<19> struct B<long> { };
static_assert(count(18, __LINE__) == 1 && count(19, __LINE__) == 1
	      && count(2, __LINE__) == 1);
// The entity a decorator of an explicit specialization sees.
consteval decorator_result is_spec(info e) {
  if (!has_template_arguments(e) || template_of(e) != ^^A)
    throw "not the specialization";
  return keep();
}
template <> @is_spec struct A<unsigned> { };

// Explicit instantiation is unaffected: the primary's decorators run.
template struct A<double>;
static_assert(count(1, __LINE__) == 2);
template int f<double>(double);
static_assert(count(4, __LINE__) == 2);

// RUN lines at the end: the test depends on its line numbers
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
