// Converted from gcc/testsuite/g++.dg/token-injection/clone-dependent.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// P4380R1 2.7 - clones of function templates whose types, default arguments
// and template parameters depend on the template parameters: dependent
// types are spelled with the clone's T0, T1, ... where their structure is
// simple; everything else (dependent default arguments, decltype, arrays
// and function types of dependent types) is carried as a tree, which works
// because the clone's template parameter list has the depth of the source's.

#include <meta>
#include <vector>
#include <utility>
#include <type_traits>
using namespace std::meta;
namespace lib {
  template <class T> int b(T x = T()) { return int(x) + 1; }               // dependent default argument
  template <class T, T v> T d(T x) { return x + v; }                       // NTTP of dependent type
  template <template <class...> class TT> int e(TT<int> const& c) { return int(c.size()); }
  template <class T> typename T::value_type f(T const& c) { return c[0]; } // typename
  template <class T> T g(std::vector<T> const& c, std::pair<T, const T*> q = {}) { return c[0]; }
  int h(auto x, auto&&... rest) { return int(x) + sizeof...(rest); }       // abbreviated
  template <int... Is> int l(std::integer_sequence<int, Is...>) { return (0 + ... + Is); }
  template <class T, class U> auto i(T const& t, U&& u) -> decltype(t + u) { return t + u; }
  template <class T, int N> int m(T (&a)[N], int (*fp)(T) = nullptr) { return N; }
  template <class T, class U = std::remove_cvref_t<T>, int K = sizeof(T)> int k(T&&) { return K; }
  template <class T> int nx(T t) noexcept(noexcept(T(t))) { return 1; }
  int df(int a, int b = sizeof(int) * 2, const char* s = "x") { return a + b; }
}
#define CLONE(name) namespace w_##name { consteval { auto d = declaration_of(^^lib::name); \
\
  queue_injection(^^{ \(d) { return \(forwarding_call_for(d, ^^{ })); } }); } }
CLONE(b) CLONE(d) CLONE(e) CLONE(f) CLONE(g) CLONE(h) CLONE(l) CLONE(i) CLONE(m) CLONE(k) CLONE(nx) CLONE(df)
int main() {
  std::vector<int> v{4, 5};
  int arr[3] = {};
  int r = w_b::b<int>() + w_b::b(2) + w_d::d<int, 3>(1) + w_e::e(v) + w_f::f(v) + w_g::g(v)
    + w_h::h(1, 2, 3) + w_l::l(std::make_integer_sequence<int, 3>()) + int(w_i::i(1, 2L)) + w_m::m(arr) + w_k::k(1) + w_k::k<int, int, 9>(1)
    + w_nx::nx(1) + w_df::df(1);
  if (r != 53) __builtin_abort();
}
