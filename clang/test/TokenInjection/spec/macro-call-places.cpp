// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
//
// A macro call may stand where the parser reads a name, a contextual
// keyword, what follows a declarator, or an item of a list that is not an
// expression: its tokens are read in its place.
#include <meta>
using seq = std::meta::token_sequence;
consteval seq nm_impl(seq, seq a) { return ^^{ \(a) }; }
consteval nm!(...) = nm_impl;

// Declared names.
struct nm!(Cls) { int m = 3; };
static_assert(Cls{}.m == 3);
enum nm!(En) { e0, e1 };
static_assert(En::e1 == 1);
enum class nm!(Scoped) { s0 };
static_assert(int(Scoped::s0) == 0);
namespace nm!(ns) { constexpr int k = 5; }
static_assert(ns::k == 5);
using nm!(Alias) = int;
static_assert(sizeof(Alias) == sizeof(int));
template <class nm!(TP), typename nm!(TQ)> struct Tm { TP t; TQ q; };
static_assert(sizeof(Tm<char, char>) == 2);
constexpr int bindings() {
  int arr[2] = {6, 7};
  auto [nm!(b0), nm!(b1)] = arr;
  return b0 + b1;
}
static_assert(bindings() == 13);
int labels() {
  int r = 1;
  goto nm!(lab);
  r = 2;
nm!(lab):
  return r;
}

// A whole template parameter.
consteval seq tp_impl(seq, seq) { return ^^{ class A }; }
consteval tp!(...) = tp_impl;
template <tp!(), int N> struct X { A a[N]; };
static_assert(sizeof(X<char, 2>) == 2);

// Mem-initializers: the id, and the whole initializer; in a constructor
// defined in its class and outside it.
struct Base { int b; };
consteval seq base_impl(seq, seq) { return ^^{ Base }; }
consteval base!(...) = base_impl;
consteval seq init_impl(seq, seq) { return ^^{ c(20) }; }
consteval init_c!(...) = init_impl;
struct D : base!() {
  int c, d;
  constexpr D() : base!(){7}, init_c!(), nm!(d)(1) {}
  constexpr D(int);
};
constexpr D::D(int) : base!(){8}, init_c!(), nm!(d){2} {}
static_assert(D{}.b == 7 && D{}.c == 20 && D{}.d == 1);
static_assert(D{0}.b == 8 && D{0}.c == 20 && D{0}.d == 2);

// Captures.
constexpr int captures(int p, int q) {
  auto l = [nm!(p), nm!(&q)] { return p + q; };
  return l();
}
static_assert(captures(2, 3) == 5);

// Contextual keywords.
consteval seq fin_impl(seq, seq) { return ^^{ final }; }
consteval fin!(...) = fin_impl;
consteval seq ovr_impl(seq, seq) { return ^^{ override }; }
consteval ovr!(...) = ovr_impl;
struct F fin!() { virtual int f() const { return 1; } };
static_assert(__is_final(F));
struct B { virtual int f() const { return 1; } };
struct O : B { int f() const ovr!() { return 2; } };

// What follows a declarator: a function body, '= delete;', an initializer.
consteval seq body_impl(seq, seq) { return ^^{ { return 4; } }; }
consteval body!(...) = body_impl;
constexpr int g() body!()
static_assert(g() == 4);
struct S {
  constexpr int m() const body!()
  int k = 1;
};
static_assert(S{}.m() == 4 && S{}.k == 1);
consteval seq del_impl(seq, seq) { return ^^{ = delete; }; }
consteval del!(...) = del_impl;
void gone(int) del!()
template <class T> concept callable = requires(T t) { gone(t); };
static_assert(!callable<int>);
consteval seq eq_impl(seq, seq a) { return ^^{ = \(a) }; }
consteval eq!(...) = eq_impl;
constexpr int v eq!(9);
static_assert(v == 9);

// An attribute.
consteval seq nd_impl(seq, seq) { return ^^{ nodiscard }; }
consteval nd!(...) = nd_impl;
[[nd!()]] int h();
[[maybe_unused, nd!()]] int h2();

// A concept name, the target of a namespace alias, a designator.
template <class T> concept nm!(Small) = sizeof(T) == 1;
static_assert(Small<char> && !Small<int>);
namespace nsa = nm!(ns);
static_assert(nsa::k == 5);
struct Agg { int first, second; };
constexpr Agg agg{.nm!(first) = 1, .nm!(second) = 2};
static_assert(agg.first == 1 && agg.second == 2);
