// Converted from gcc/testsuite/g++.dg/decorators/set-body-ctor.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections %s -o %t
// RUN: %t
// std::meta::set_body on constructors and destructors: a new body without
// a ctor-initializer keeps the written one (in the class and out of it,
// also for a function-try-block); a new body with one replaces it;
// body_tokens_of gives the compound-statement only; a destructor.

#include <meta>

using info = std::meta::info;
using namespace std::meta;

int trace = 0;

consteval decorator_result wrap(info f) {
  auto old = body_tokens_of(function_body_of(f));
  set_body(f, ^^{ { trace += 100; \tokens(old) } });
  return keep();
}

consteval decorator_result reinit(info f) {
  set_body(f, ^^{ : Base(5), a(10), b{20} { trace += 1000; } });
  return keep();
}

consteval decorator_result guard(info f) {
  set_body(f, ^^{ try { trace += 7; } catch (...) { } });
  return keep();
}

struct Base { int x; Base(int v) : x(v) { } };

struct A : Base {
  int a, b;
  @wrap A() : Base(1), a(2), b{3} { trace += 1; }
  @reinit A(int) : Base(5), a(0), b(0) { }
  @guard A(long) : Base(6), a(7), b(8) { }
  A(char);
  @wrap ~A() { trace += 10000; }
};

@wrap A::A(char) : Base(9), a{(1, 2)}, b(3) { trace += 2; }

int main() {
  {
    A x;
    if (x.x != 1 || x.a != 2 || x.b != 3 || trace != 101) __builtin_abort();
  }
  if (trace != 10201) __builtin_abort();
  trace = 0;
  {
    A y(0);
    if (y.x != 5 || y.a != 10 || y.b != 20 || trace != 1000) __builtin_abort();
    A z(0L);
    if (z.x != 6 || z.a != 7 || z.b != 8 || trace != 1007) __builtin_abort();
    A w('c');
    if (w.x != 9 || w.a != 2 || w.b != 3 || trace != 1109) __builtin_abort();
  }
}
