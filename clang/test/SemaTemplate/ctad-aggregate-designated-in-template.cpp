// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// expected-no-diagnostics

// Class template argument deduction for an aggregate with designated
// initializers, in a template: done again at the instantiation, where the
// designators had been resolved to the fields of the specialization deduced
// at the definition. They are looked up again in the class template.

template <class P> struct A { P p; int k = 0; };
struct L { bool operator()(int) const { return true; } };
inline constexpr L lv{};
inline constexpr auto lam = [](int) { return true; };

template <class T> struct X {
  static constexpr auto a = A{ .p = 3 };
  static constexpr auto b = A{ .p = lv, .k = 1 };
  static constexpr auto c = A{ .p = lam, .k = 2 };
  static constexpr auto d = A{ .p = T{} };
};
template struct X<long>;
static_assert(X<long>::b.k == 1 && X<long>::c.k == 2);

template <class T> constexpr auto vt = A{ .p = sizeof(T), .k = 4 };
static_assert(vt<int>.p == sizeof(int) && vt<int>.k == 4);

template <class T> int f() { auto v = A{ .p = T(5) }; return v.p; }
int r = f<int>();
