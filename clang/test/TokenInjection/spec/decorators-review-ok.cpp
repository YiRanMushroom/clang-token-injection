// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Wmissing-declarations -Xclang -verify %s
// expected-no-diagnostics

// What works around decorated declarations (spec 7.1, 7.2, 8.2, 11.1, 12.4,
// 12.5, 13.2).
#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval decorator_result same(info) { return keep(); }

// 11.1: replacing tokens may begin with attributes, at every scope.
consteval decorator_result rattr(info f) {
  return replace(^^{ [[nodiscard]] constexpr int \(id(identifier_of(f)))() { return 4; } });
}
consteval decorator_result rv(info v) {
  return replace(^^{ [[maybe_unused]] constexpr int \(id(identifier_of(v))) = 4; });
}
consteval decorator_result ralign(info v) {
  return replace(^^{ alignas(16) constexpr int \(id(identifier_of(v))) = 4; });
}
consteval decorator_result rgnu(info v) {
  return replace(^^{ __attribute__((unused)) constexpr int \(id(identifier_of(v))) = 4; });
}
consteval decorator_result rdec(info v) {
  return replace(^^{ @same [[maybe_unused]] constexpr int \(id(identifier_of(v))) = 4; });
}
consteval decorator_result rsv(info v) {
  return replace(^^{ [[maybe_unused]] static constexpr int \(id(identifier_of(v))) = 4; });
}
@rattr int fa();
@rv int va;
@ralign int vb;
@rgnu int vc;
@rdec int vd;
static_assert(fa() == 4 && va == 4 && vb == 4 && vc == 4 && vd == 4);
struct M { @rsv int mv; };
static_assert(M::mv == 4);
constexpr int blk() {
  @rv int bv;
  @rgnu int bw;
  return bv + bw;
}
static_assert(blk() == 8);

// 12.4: a member class is decorated on its definition, for each E<X>.
consteval decorator_result idd(info c) { return add_members(^^{ static constexpr int id = 1; }); }
consteval decorator_result cnt(info c) {
  return define_outside(^^{ constexpr int \(id("ran_", identifier_of(c))) = 1; });
}
template <class T> struct E {
  @idd struct In { };
};
static_assert(E<int>::In::id == 1 && E<char>::In::id == 1);
template <class T> struct E2 {
  @cnt struct In2 { };
};
E2<int>::In2 x2;
static_assert(ran_In2 == 1);

// 12.5: an explicit specialization of a member class, or of a member class
// template, runs only its own decorators.
consteval decorator_result boom(info) { throw "the template's decorator ran"; }
template <class T> struct F {
  @boom struct In { };
};
template <> struct F<char>::In { };
template <> @idd struct F<long>::In { };
static_assert(F<long>::In::id == 1);
template <class T> struct F2 {
  @boom template <class U> struct MT { };
};
template <> template <class U> struct F2<char>::MT { };
F2<char>::MT<int> mt;

// 13.2: the tokens of a constructor with braced mem-initializers reach to
// the end of its body.
consteval decorator_result keep_tokens(seq d) { return replace(^^{ \(d) }); }
consteval decorator_result drop(seq) { return discard(); }
struct S {
  int x, y;
  @keep_tokens constexpr S() : x{1}, y{2} { }
  @keep_tokens constexpr S(int a) : x(a), y{a} { x = 3; }
  @keep_tokens S(long) try : x{1}, y{2} { } catch (...) { }
  @keep_tokens constexpr S(char) : x{1}, y{2} { } int after = 5;
};
static_assert(S().y == 2 && S(7).x == 3 && S('c').after == 5);
struct D {
  @drop D() : a{1} { }   // nothing is left of it, and nothing is diagnosed
  @drop int f() { return 1; }
  @drop int g;
  int a;
};
static_assert(sizeof(D) == sizeof(int));

// 7.1/7.2: an object whose operator() takes the tokens is a token decorator.
namespace ns {
  struct Obj { consteval decorator_result operator()(seq d) const { return replace(^^{ constexpr \(d) }); } };
  constexpr Obj obj{};
  consteval Obj factory(int) { return Obj{}; }
}
constexpr auto lam = [](seq d) consteval -> decorator_result { return replace(^^{ constexpr \(d) }); };
@ns::obj int v8 = 1;
@ns::Obj{} int v9 = 1;
@ns::factory(3) int v10 = 1;
@lam int v11 = 1;
static_assert(v8 == 1 && v9 == 1 && v10 == 1 && v11 == 1);

// 8.2: '= delete' and '= default' are the body: the decorators run before
// it, and set_body replaces it.
consteval decorator_result open(info f) { if (!is_open(f)) throw "not open"; return keep(); }
consteval decorator_result sb(info f) { set_body(f, ^^{ { return 42; } }); return keep(); }
@open int f0() = delete;
@sb constexpr int f1() = delete;
static_assert(f1() == 42);
struct T {
  @open T() = default;
  @open T(const T &) = default;
  @open T(int) = delete;
  @sb constexpr int n() = delete;
  int v;
};
static_assert(__is_trivially_copyable(T) && !__is_constructible(T, int));
static_assert(T{}.n() == 42);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Wmissing-declarations -Xclang -verify %s
