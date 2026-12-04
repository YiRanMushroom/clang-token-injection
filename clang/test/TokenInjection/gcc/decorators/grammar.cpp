// Converted from gcc/testsuite/g++.dg/decorators/grammar.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Decorator grammar (user decision): @ is followed by a name, possibly
// qualified and with template arguments, and at most one call; any other
// expression in parentheses.  Attributes before or after the decorators.

#include <meta>

using dr = std::meta::decorator_result;

namespace ns {
  consteval dr same(std::meta::info) { return std::meta::keep(); }
  // Define the declared function.
  template <int N>
  consteval dr plus(std::meta::info p) {
    return std::meta::define_outside(^^{ int \(std::meta::id(identifier_of(p)))() { return \(std::meta::reflect_constant(N)); } });
  }
  struct Maker {
    int k;
    consteval dr operator()(std::meta::info p) const {
      return std::meta::define_outside(^^{ int \(std::meta::id(identifier_of(p)))() { return \(std::meta::reflect_constant(k)); } });
    }
  };
  consteval Maker make(int k) { return Maker{k}; }
  namespace inner { constexpr Maker five{5}; }
}
struct T0 { int v = 7; };

@ns::same int a() { return 1; }
@::ns::same int b() { return 2; }
@ns::plus<3> int c();
@ns::make(4) int d();
@ns::inner::five int e();
@(ns::make(2 + 4)) int f();
@(ns::plus<1 + 6>) int g();
@ns::same @ns::same int h() { return 8; }
// The declaration has its attributes, wherever they were written: while
// the decorators run (before the body) [[nodiscard]] int i() is 9 tokens;
// once it is final, [[nodiscard]] int i() { return 9; } is 14.
template <int N>
consteval void sized_fin(std::meta::info p) {
  if (declaration_tokens_of(p).size() != N)
    throw std::meta::exception(u8"wrong final token count", ^^p);
}
template <int N, int M>
consteval dr sized(std::meta::info p) {
  if (declaration_tokens_of(p).size() != N)
    throw std::meta::exception(u8"wrong token count", ^^p);
  return std::meta::on_finalize(^^sized_fin<M>);
}
[[nodiscard]] @sized<9, 14> int i() { return 9; }
@sized<9, 14> [[nodiscard]] int j() { return 10; }
[[maybe_unused]] @ns::same [[nodiscard]] int k() { return 11; }
// A declaration that begins with :: follows a parenthesized decorator.
@(ns::same) ::T0 t0() { return {}; }
// After a template-head, in a class.
template <class T> [[nodiscard]] @ns::same T tf(T x) { return x; }
template <class T> @ns::same [[nodiscard]] T tg(T x) { return x + 1; }
struct S {
  [[nodiscard]] @ns::same int m() const { return 12; }
  @ns::same [[nodiscard]] static int n() { return 13; }
};

int main() {
  if (a() != 1 || b() != 2 || c() != 3 || d() != 4 || e() != 5 || f() != 6
      || g() != 7 || h() != 8 || i() != 9 || j() != 10 || k() != 11
      || t0().v != 7)
    __builtin_abort ();
  if (tf(1) != 1 || tg(1) != 2 || S{}.m() != 12 || S::n() != 13)
    __builtin_abort ();
}
