// Converted from gcc/testsuite/g++.dg/decorators/set-default-argument.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections %s -o %t
// RUN: %t
// std::meta::set_initializer on function parameters: sets, replaces or
// (empty sequence) removes a default argument while the function's
// decorators run; the default arguments written in the declarator of a
// decorated function declared outside a class are not parsed before its
// decorators.  Namespace-scope declarations and definitions, out-of-class
// member function definitions, member functions declared in their class
// (default arguments parsed at the end of the class: also from a consteval
// block in the class), function templates decorated before their
// template-head, member function templates; is_open and
// initializer_tokens_of on parameters; the wrap idiom.

#include <meta>

using info = std::meta::info;
using namespace std::meta;

consteval bool same(token_sequence a, token_sequence b) { return a == b; }

// Every parameter gets the default argument 10 + its position.
consteval decorator_result numbered(info f) {
  int i = 0;
  for (info p : parameters_of(f))
    {
      if (!is_open(p)) throw "parameter closed";
      set_initializer(p, ^^{ = 10 + \(std::meta::reflect_constant(i)) });
      ++i;
    }
  return keep();
}

// The wrap idiom: the written default argument, doubled.
consteval decorator_result doubled(info f) {
  for (info p : parameters_of(f))
    {
      auto old = initializer_tokens_of(p);
      if (old.size() == 0)
	continue;
      if (old[0] != ^^{ = }[0]) throw "not = e";
      token_sequence e;
      for (std::size_t i = 1; i < old.size(); ++i)
	e += token_sequence{old[i]};
      set_initializer(p, ^^{ = 2 * (\tokens(e)) });
    }
  return keep();
}

// The default argument of the first parameter is removed.
consteval decorator_result drop_first(info f) {
  auto ps = parameters_of(f);
  set_initializer(ps[0], ^^{ });
  return keep();
}

consteval decorator_result tokens_seen(info f) {
  auto ps = parameters_of(f);
  if (!same(initializer_tokens_of(ps[0]), ^^{ }))
    throw "no default";
  if (!same(initializer_tokens_of(ps[1]), ^^{ = sizeof(long) + 1 }))
    throw "written";
  if (!same(default_argument_of(ps[1]), ^^{ sizeof(long) + 1 }))
    throw "default_argument_of";
  return keep();
}

@numbered int f1(int a, int b);
int f1(int a, int b) { return a * 100 + b; }

@doubled int f2(int a, int b = 3 + 1) { return a * 100 + b; }

// The written default arguments are not parsed before the decorators run:
// the decorator replaces one that names a function declared later.
consteval decorator_result fix(info f) {
  set_initializer(parameters_of(f)[0], ^^{ = 5 });
  return keep();
}
@fix int f3(int a = later()) { return a; }

@drop_first int f4(int a = 1, int b = 2);
int f4(int a, int b) { return a + b; }

@tokens_seen int f5(int a, long b = sizeof(long) + 1) { return a + b; }

// A default argument added to a later declaration.
consteval decorator_result first_only(info f) {
  set_initializer(parameters_of(f)[0], ^^{ = 7 });
  return keep();
}
int f7(int a, int b = 2);
@first_only int f7(int a, int b) { return a * 10 + b; }

// Function templates decorated before their template-head.
@doubled template <class T>
T g1(T a, T b = T(4)) { return a + b; }
@numbered template <class T>
T g2(T a, int b);
template <class T>
T g2(T a, int b) { return a * 100 + b; }

// The function's own decorator (a member function: its default arguments
// are parsed after the class, so the new one may name a later member).
consteval decorator_result times_c(info f) {
  if (!is_open(parameters_of(f)[0])) throw "m6 closed";
  set_initializer(parameters_of(f)[0], ^^{ = c * 10 });
  return keep();
}

struct S {
  @numbered int m1(int a, int b) { return a * 100 + b; }
  @doubled int m2(int a = 1, int b = c) const { return a * 100 + b; }
  static constexpr int c = 3;
  @drop_first static int m3(int a = 1, int b = 2) { return a + b; }
  int m4(int a, int b);
  @numbered template <class T> T m5(T a, int b) { return a * 100 + b; }
  @times_c int m6(int a, int b = 4) { return a + b; }
  S(int x = 0) : v(x) { }
  int v;
};
@first_only int S::m4(int a, int b = 3) { return a * 10 + b; }

int later() { return 99; }

int main() {
  if (f1() != 1011 || f1(1) != 111)
    __builtin_abort();
  if (f2(1) != 108)
    __builtin_abort();
  if (f3() != 5)
    __builtin_abort();
  if (f4(1) != 3)
    __builtin_abort();
  if (f5(1) != 10)
    __builtin_abort();
  if (f7() != 72)
    __builtin_abort();
  if (g1(1) != 9 || g1(1.5) != 9.5)
    __builtin_abort();
  if (g2(1) != 111 || g2<long>() != 1011)
    __builtin_abort();
  S s;
  if (s.m1() != 1011 || s.m2() != 206 || S::m3(5) != 7)
    __builtin_abort();
  if (s.m4() != 73 || s.m5(2) != 211 || s.m6() != 34)
    __builtin_abort();
}
