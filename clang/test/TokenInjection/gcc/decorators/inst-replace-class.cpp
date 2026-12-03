// Converted from gcc/testsuite/g++.dg/decorators/inst-replace-class.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Replace at instantiation: an on_instantiation hook defines some
// specializations differently.

#include <meta>

using namespace std::meta;

template <class T> struct Base { T b = 5; };

consteval decorator_result per_arg(info spec) {
  info a = template_arguments_of(spec)[0];
  if (a == ^^int)
    return replace(^^{ struct Box { long wide = 21; int twice() const { return 2 * (int) wide; } }; });
  if (a == ^^double)
    return replace(^^{ struct Box { }; });
  if (a == ^^char)
    return replace(^^{ struct Box : Base<T> { T c = 'x'; }; });
  if (a == ^^long)
    return replace(^^{ class [[nodiscard]] alignas(32) Box final { int hidden = 3; public: int get() const { return hidden; } }; });
  return keep();
}
consteval decorator_result hooked(info) { return on_instantiation(^^per_arg); }

@hooked template <class T> struct Box { T v; };

// Members used through the replaced specialization from other templates.
template <class T> int use_twice(const Box<T>& b) { return b.twice(); }
template <class U> struct User { Box<U> box; int get() { return box.twice(); } };

static_assert(sizeof(Box<int>) == sizeof(long));
static_assert(alignof(Box<int>) == alignof(long));
static_assert(__is_empty(Box<double>));
static_assert(__is_base_of(Base<char>, Box<char>));
static_assert(sizeof(Box<short>) == sizeof(short));
static_assert(alignof(Box<long>) == 32 && __is_final(Box<long>));
static_assert(!__is_aggregate(Box<long>));

int main() {
  Box<int> b;
  if (b.twice() != 42 || use_twice(b) != 42)
    __builtin_abort ();
  User<int> u;
  if (u.get() != 42)
    __builtin_abort ();
  Box<char> c;
  if (c.c != 'x' || c.b != 5)
    __builtin_abort ();
  Box<short> s{3};
  if (s.v != 3)
    __builtin_abort ();
  Box<long> l;
  if (l.get() != 3)
    __builtin_abort ();
}
