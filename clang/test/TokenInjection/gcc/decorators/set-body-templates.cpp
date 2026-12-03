// Converted from gcc/testsuite/g++.dg/decorators/set-body-templates.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections %s -o %t
// RUN: %t
// std::meta::set_body in templates.  A member function of a class template
// whose decorator runs per specialization: the new tokens are that
// specialization's body (non-dependent, template parameter names bound).
// A function template decorated after its template-head: per
// specialization, at its first use.  A function template decorated before
// its template-head: the template's body is replaced before it is parsed.
// A member function template.  Return type deduction.

#include <meta>
#include <type_traits>

using info = std::meta::info;
using namespace std::meta;

int calls = 0;

consteval decorator_result counted(info f) {
  if (!is_open(f)) throw "closed";
  auto old = body_tokens_of(function_body_of(f));
  set_body(f, ^^{ { ++calls; \tokens(old) } });
  return keep();
}

consteval decorator_result sized(info f) {
  // A body per specialization: the size of the template argument.
  info t = template_arguments_of(parent_of(f))[0];
  set_body(f, ^^{ { return \(reflect_constant(size_of(t))) + sizeof(T) * 0; } });
  return keep();
}

template <class T>
struct Box {
  T v;
  @counted T get() const { return v; }
  @sized int size() const;
};

template <class T>
int Box<T>::size() const { return -1; }

template <class T>
@counted T twice(T x) { return x + x; }

consteval decorator_result plus_one(info f) {
  auto old = body_tokens_of(function_body_of(f));
  set_body(f, ^^{ { return 1 + [&] \tokens(old) (); } });
  return keep();
}

@plus_one template <class T>
auto thrice(T x) { return x + x + x; }

struct M {
  @counted template <class T> int conv(T x) { return int(x); }
};

consteval decorator_result per_type(info f) {
  info t = template_arguments_of(f)[0];
  if (t == ^^int)
    set_body(f, ^^{ { return 100; } });
  return keep();
}

template <class T>
@per_type int pick(T) { return 0; }

int main() {
  Box<int> b{4};
  if (b.get() != 4 || calls != 1) __builtin_abort();
  Box<double> d{2.5};
  if (d.get() != 2.5 || calls != 2) __builtin_abort();
  if (b.size() != 4 || Box<char>{}.size() != 1) __builtin_abort();
  if (twice(3) != 6 || calls != 3) __builtin_abort();
  if (twice(1.5) != 3.0 || calls != 4) __builtin_abort();
  if (thrice(2) != 7 || thrice(1L) != 4L) __builtin_abort();
  static_assert(std::is_same_v<decltype(thrice(1L)), long>);
  M m;
  if (m.conv(2.0) != 2 || calls != 5) __builtin_abort();
  if (pick(1) != 100 || pick('c') != 0) __builtin_abort();
}
