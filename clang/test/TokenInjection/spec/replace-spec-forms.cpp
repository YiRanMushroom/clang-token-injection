// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s
// XFAIL: *
// SPEC-REPLACE-SPEC-FORMS: spec 12.2 (P3294 85a736e, ef79ce5, user rulings, review
// [3.13]): a replacing class is declared with std::meta::decl_of(c), the start
// of a declaration of c's kind up to its name: for a class,
// the class-key of the original and an entity token for c, so a
// specialization needs no template <> and no arguments. It works for plain
// classes too. For a specialization, template <> struct \(c) and the
// template's name are errors. Variable and alias templates interpolate the
// name: constexpr long \(v) = 7;. The fork has no decl_of yet.
#include <meta>
#include <type_traits>
using namespace std::meta;

struct Base { int b = 1; };

// A specialization, with a base.
consteval decorator_result rep(info c) {
  return replace(^^{ \(decl_of(c)) : Base { long v; }; });
}
template <class T> @rep struct V { T v; };
static_assert(std::is_same_v<decltype(V<int>{}.v), long>);
static_assert(std::is_base_of_v<Base, V<int>>);

// The class-key of the original: class, so v is private.
consteval decorator_result repk(info c) {
  return replace(^^{ \(decl_of(c)) { long v; public: long get() { return v; } }; });
}
template <class T> @repk class K { public: T v; };
static_assert(std::is_same_v<decltype(K<int>{}.get()), long>);

// A plain class.
consteval decorator_result repp(info c) {
  return replace(^^{ \(decl_of(c)) { long x; }; });
}
@repp struct P { int x; };
static_assert(std::is_same_v<decltype(P{}.x), long>);

// For a specialization, the other spellings are errors.
consteval decorator_result rep_tmpl(info c) {
  return replace(^^{ template <> struct \(c) { long v; }; }); // expected-error-re {{{{.*}}decl_of{{.*}}}}
}
template <class T> @rep_tmpl struct W1 { T v; };
W1<int> w1;
consteval decorator_result rep_name(info) {
  return replace(^^{ struct W2 { long v; }; }); // expected-error-re {{{{.*}}decl_of{{.*}}}}
}
template <class T> @rep_name struct W2 { T v; };
W2<int> w2;

// Variable and alias templates: the name interpolated.
consteval decorator_result repv(info v) { return replace(^^{ constexpr long \(v) = 7; }); }
template <class T> @repv constexpr int vt = 1;
static_assert(vt<int> == 7 && std::is_same_v<decltype(vt<int>), const long>);
consteval decorator_result repa(info a) { return replace(^^{ using \(a) = long; }); }
template <class T> @repa using at = T;
static_assert(std::is_same_v<at<int>, long>);
