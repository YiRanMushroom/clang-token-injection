// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec chapter 7: decorators, syntax.
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

// 7.1 What a decorator is.
consteval decorator_result same(info target) { return keep(); }
consteval decorator_result other(info target) { return keep(); }
@same int a();

consteval void v(info) { }
@v int k(); // expected-error {{decorator must return}}

// 7.2 Giving arguments.
struct Maker {
  int k;
  consteval decorator_result operator()(info target) const {
    annotate(target, reflect_constant(k));
    return keep();
  }
};
consteval Maker make(int k) { return Maker{k}; }
constexpr Maker five{5};

@make(4) int d();
@five int e();
@Maker{ .k = 6 } int f();
@(make(2 + 4)) int g();
static_assert(extract<int>(annotations_of(^^d)[0]) == 4);
static_assert(extract<int>(annotations_of(^^e)[0]) == 5);
static_assert(extract<int>(annotations_of(^^f)[0]) == 6);
static_assert(extract<int>(annotations_of(^^g)[0]) == 6);

// 7.3 What may be written after @.
namespace ns { consteval decorator_result same(info) { return keep(); } }
template <int N> consteval decorator_result plus(info target) {
  annotate(target, reflect_constant(N));
  return keep();
}
constexpr bool cond = true;

@ns::same int b();
@plus<3> int c();
static_assert(extract<int>(annotations_of(^^c)[0]) == 3);
@(cond ? same : other) int h();

@same @same int h2();
[[nodiscard]] @same int i();
@same [[nodiscard]] int j();

// One declaration, one declarator.
@same int x, y; // expected-error {{a decorated declaration must declare a single entity}}

// 7.5 What can be decorated.
@same struct Cls { @same int m; @same void mf(); @same static int sm; @same using MA = int; };
@same struct FwdCls;
@same enum class En { a };
@same int var = 0;
@same using Alias = int;
template <class T> @same concept Con = true;
void block_alias() { @same using L = int; }
template <class T> @same struct TS { };
template <> @same struct TS<int> { };

namespace M { void used(); }
namespace N { }
template <class T> struct X { };

auto l = @same [] { return 1; }; // expected-error {{unexpected '@'}}
@same struct { } anon_a;          // expected-error {{a decorated declaration must declare a single entity}}
@same struct S2 { } s2;           // expected-error {{a decorated declaration must declare a single entity}}
@same using M::used;                // expected-error {{using-declaration}}
@same using namespace N;          // expected-error {{using-directive}}
@same template struct X<int>;     // expected-error {{explicit instantiation}}
@same static_assert(true);        // expected-error {{static_assert}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
