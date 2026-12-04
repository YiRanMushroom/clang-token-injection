// RUN: %clang_cc1 -std=c++20 -emit-llvm-only %s -verify
// RUN: %clang_cc1 -std=c++20 -emit-llvm-only %s -verify -fexperimental-new-constant-interpreter

// C++23 [expr.const]: a non-constant immediate invocation that is a
// subexpression of an immediate invocation is not an error on its own; only
// the outermost immediate invocation is checked (as GCC). Here the nested
// invocation sits under an implicit conversion.

namespace chained {
struct G {
  int n = 0;
  consteval G &add(int k) { n += k; return *this; }
  consteval int build() const { return n; }
};
int g = G().add(1).build();
int f() { int x = G().add(1).build(); return x; }
int f2() { const int x = G().add(1).build(); return x; }
} // namespace chained

namespace heap {
struct A {
  int *p = new int(42);
  consteval int ret_i() const { return p ? *p : 0; }
  consteval A ret_a() const { return A{}; }
  constexpr ~A() { delete p; }
};
consteval const A &to_lvalue_ref(const A &&a) { return a; }
consteval int by_value_a(A a) { return a.ret_i(); }
void test() {
  { int k = A().ret_i(); }
  { int k = A().ret_a().ret_i(); }
  { A k = to_lvalue_ref(A().ret_a()); }
  // expected-error@-1 {{call to consteval function 'heap::to_lvalue_ref' is not a constant expression}}
  // expected-note@-2 {{reference to temporary is not a constant expression}}
  // expected-note@-3 {{temporary created here}}
  { int k = by_value_a(A()); }
  { int k = by_value_a(A().ret_a()); }
}
} // namespace heap

namespace uninit {
struct f { int g; constexpr ~f() {} };
struct h {
  consteval h(char *) {}
  consteval operator int() const { return 1; }
  f i;
};
int test() { return h{nullptr}; }
} // namespace uninit
