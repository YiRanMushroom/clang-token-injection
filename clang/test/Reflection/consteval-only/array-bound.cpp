// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
// expected-no-diagnostics

// P4101: an array bound is constant-evaluated; a consteval call producing a
// reflection in it is fine, as a reflection written directly is (GCC:
// g++.dg/reflect/current_function1.C, current_namespace1.C).

namespace std::meta {
using info = decltype(^^int);
}
consteval std::meta::info same(std::meta::info r) { return r; }

namespace Q {
int a[2];
int arr[same(^^a) == ^^a ? 2 : 3];
static_assert(sizeof(arr) == 2 * sizeof(int));
int (&g())[same(^^a) == ^^a ? 2 : 3];
auto h() -> int (&)[same(^^a) == ^^a ? 2 : 3] { return a; }
void k(int (&p)[same(^^a) == ^^a ? 2 : 3]);
void l() {
  auto f = []() -> int (&)[same(^^a) == ^^a ? 2 : 3] { return a; };
  int local[same(^^int) == ^^int ? 1 : 2];
  static_assert(sizeof(local) == sizeof(int));
}
} // namespace Q
