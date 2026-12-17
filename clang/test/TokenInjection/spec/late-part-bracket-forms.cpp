// Spec 3.3, 3a.2 (MACRO-3, -fexperimental-macro-support): a call written
// name![...] or name!{...} makes the part it is in read late, as name!(...):
// the three bracket forms are the same call. So a typed macro with a
// dependent argument is chosen at the instantiation, and the declarations a
// plain block of its expansion makes are seen by the code after it
// (gtl::conditional_compile!{...} in a template).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
#include <meta>
#include <gtl/syntax>
using namespace std::meta;
using seq = std::meta::token_sequence;
consteval seq sq_impl(seq, seq a) { return ^^{ ((\(a))*(\(a))) }; }
consteval sq!(int) = sq_impl;
template <class T> constexpr int g(T t) { return sq![t]; }
template <class T> constexpr int h(T t) { return sq!{t}; }
static_assert(g(3) == 9 && h(4) == 16);
consteval seq blk_impl(seq, seq) { return ^^{ consteval { queue_injection(^^{ int k = 5; }); } }; }
consteval blk!(...) = blk_impl;
template <class T> constexpr int f1() { blk!{} return k; }
template <class T> constexpr int f2() { blk![] return k; }
template <class T> constexpr int f3() { int r = 0; blk!{ x } r = k; return r; }
static_assert(f1<int>() == 5 && f2<int>() == 5 && f3<int>() == 5);
template <class T> struct C { blk!{} constexpr int get() { return k; } };
static_assert(C<int>{}.get() == 5);
template <class T> constexpr int cc() {
  gtl::conditional_compile!{ if (true) { int k = 6; } }
  return k;
}
static_assert(cc<int>() == 6);
