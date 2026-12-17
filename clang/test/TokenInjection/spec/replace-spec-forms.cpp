// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s
// SPEC-REPLACE-SPEC-FORMS: spec 12.2 (P3294 85a736e, ef79ce5, user rulings, review
// [3.13]): a replacing class is declared with std::meta::decl_of(c), the start
// of a declaration of c's kind up to its name: for a class,
// the class-key of the original and an entity token for c, so a
// specialization needs no template <> and no arguments. It works for plain
// classes too. For a specialization, template <> struct \(c) and the
// template's name are errors. Variable and alias templates interpolate the
// name: constexpr long \(v) = 7;. decl_of of a variable, an alias and a
// function gives their specifiers, type, parameters and qualifiers; a
// constructor's member initializers are written after it.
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
  return replace(^^{ template <> struct \(c) { long v; }; });
}
template <class T> @rep_tmpl struct W1 { T v; }; // expected-error {{the declaration that replaces the specialization 'W1<int>' begins with 'std::meta::decl_of' of it (not 'template <>')}}
W1<int> w1; // expected-note {{in instantiation}}
consteval decorator_result rep_name(info) {
  return replace(^^{ struct W2 { long v; }; });
}
template <class T> @rep_name struct W2 { T v; }; // expected-error {{(not the name of its template)}}
W2<int> w2; // expected-note {{in instantiation}}

// Variable and alias templates: the name interpolated.
consteval decorator_result repv(info v) { return replace(^^{ constexpr long \(v) = 7; }); }
template <class T> @repv constexpr int vt = 1;
static_assert(vt<int> == 7 && std::is_same_v<decltype(vt<int>), const long>);
consteval decorator_result repa(info a) { return replace(^^{ using \(a) = long; }); }
template <class T> @repa using at = T;
static_assert(std::is_same_v<at<int>, long>);

// decl_of of a variable, an alias, a function, a member function and a
// constructor, put in as they are.
consteval decorator_result repvd(info v) { return replace(^^{ \(decl_of(v)) = 9; }); }
template <class T> @repvd constexpr int vd = 1;
static_assert(vd<int> == 9 && std::is_same_v<decltype(vd<int>), const int>);
consteval decorator_result repad(info a) { return replace(^^{ \(decl_of(a)) = long; }); }
template <class T> @repad using ad = T;
static_assert(std::is_same_v<ad<int>, long>);
consteval decorator_result repf(info f) { return replace(^^{ \(decl_of(f)) { return a * 2; } }); }
@repf constexpr int fd(int a) { return a; }
static_assert(fd(4) == 8);
consteval decorator_result repm(info f) { return replace(^^{ \(decl_of(f)) { return 3; } }); }
consteval decorator_result repc(info f) { return replace(^^{ \(decl_of(f)) : v(1) { } }); }
struct M {
  int v;
  @repc constexpr M(int) noexcept : v(0) {}
  @repm constexpr int get() const & noexcept { return v; }
};
static_assert(M(5).v == 1);
constexpr M mm(5);
static_assert(mm.get() == 3 && noexcept(mm.get()));

// A token decorator brought in with then() on a specialization receives its
// declaration as decl_of begins it (struct \(^^X<int>) { T v; };), then the
// rest as the template has it, T read as int.
consteval decorator_result swap_body(token_sequence d) {
  return replace(^^{ \(d.subseq(0, 2)) { long w; }; });
}
consteval decorator_result th(info) { return then(^^swap_body); }
template <class T> @th struct X { T v; };
X<int> x;
static_assert(std::is_same_v<decltype(x.w), long>);
consteval decorator_result as_is(token_sequence d) {
  if (d.size() != 8) throw 1;     // struct \(^^Y<int>) { T v ; } ;  plus the ';'
  return replace(d);
}
consteval decorator_result tha(info) { return then(^^as_is); }
template <class T> @tha struct Y { T v; };
static_assert(std::is_same_v<decltype(Y<long>{}.v), long>);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -verify %s
