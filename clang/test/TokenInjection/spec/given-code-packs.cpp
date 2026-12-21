// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

// Code given to a specialization of a variadic template (set_body,
// set_initializer) names its packs as written: folds, sizeof... and pack
// expansions, for a pack of two, a pack of one and an empty pack.
#include <meta>
#include <type_traits>
using namespace std::meta;

consteval decorator_result sum(info f) {
  set_body(f, ^^{ { return (0 + ... + v); } });
  return keep();
}
consteval decorator_result count(info f) {
  set_body(f, ^^{ { return sizeof...(Ts); } });
  return keep();
}
consteval decorator_result last(info f) {
  set_body(f, ^^{ { int a[] = {-1, static_cast<int>(v)...}; return a[sizeof...(v)]; } });
  return keep();
}

template <class... Ts> struct S {
  @sum constexpr int add(Ts... v);
  @count constexpr unsigned long n();
  @last constexpr int back(Ts... v);
};
static_assert(S<int, int>().add(1, 2) == 3);
static_assert(S<int>().add(5) == 5);
static_assert(S<>().add() == 0);
static_assert(S<int, long, char>().n() == 3);
static_assert(S<int>().n() == 1);
static_assert(S<>().n() == 0);
static_assert(S<int, long>().back(4, 7) == 7);
static_assert(S<>().back() == -1);

// A function template.
template <class... Ts> @sum constexpr int fadd(Ts... v);
static_assert(fadd(1, 2, 3) == 6);
static_assert(fadd(4) == 4);
static_assert(fadd() == 0);

// Initializers: of a static data member, a default member initializer, a
// variable template and a local variable.
consteval decorator_result count_init(info v) {
  set_initializer(v, ^^{ = sizeof...(Ts) });
  return keep();
}
consteval decorator_result sum_init(info v) {
  set_initializer(v, ^^{ { (0 + ... + Ns) } });
  return keep();
}
template <class... Ts> struct C {
  @count_init static constexpr unsigned long n = 9;
  @count_init unsigned long m = 9;
};
static_assert(C<int, char>::n == 2);
static_assert(C<int>::n == 1);
static_assert(C<>::n == 0);
static_assert(C<int, char>().m == 2);
static_assert(C<>().m == 0);
template <int... Ns> struct N {
  @sum_init static constexpr int s = 9;
};
static_assert(N<1, 2, 3>::s == 6);
static_assert(N<4>::s == 4);
static_assert(N<>::s == 0);
template <class... Ts> @count_init constexpr unsigned long vt = 9;
static_assert(vt<int, int, int> == 3);
static_assert(vt<> == 0);
template <class... Ts> constexpr unsigned long local() {
  @count_init unsigned long k = 9;
  return k;
}
static_assert(local<int, long>() == 2);
static_assert(local<>() == 0);

// A parameter of the specialization spliced into its body: the pattern's
// parameter, an element of a pack indexed in it.
consteval decorator_result twice_first(info f) {
  set_body(f, ^^{ { return \(parameters_of(f)[0]) * 2; } });
  return keep();
}
consteval decorator_result second(info f) {
  set_body(f, ^^{ { return \(parameters_of(f)[1]); } });
  return keep();
}
template <class... Ts> @twice_first constexpr int tf(int a, Ts... v);
static_assert(tf(21, 1, 2) == 42);
static_assert(tf(4) == 8);
template <class... Ts> @second constexpr int sec(int a, Ts... v);
static_assert(sec(1, 7, 9) == 7);

// The type a replacement gives a specialization of an alias or variable
// template names the template's parameters, a pack as written.
consteval decorator_result ptr(info a) { return replace(^^{ using \(a) = T *; }); }
template <class T> @ptr using P = T;
static_assert(std::is_same_v<P<int>, int *>);
consteval decorator_result fn(info a) {
  return replace(^^{ using \(a) = void (*)(Ts...); });
}
template <class... Ts> @fn using F = int;
static_assert(std::is_same_v<F<int, char>, void (*)(int, char)>);
static_assert(std::is_same_v<F<long>, void (*)(long)>);
static_assert(std::is_same_v<F<>, void (*)()>);
consteval decorator_result arr(info v) {
  return replace(^^{ constexpr int \(v)[sizeof...(Ts) + 1] = {}; });
}
template <class... Ts> @arr constexpr int V = 0;
static_assert(sizeof(V<int, int>) == 3 * sizeof(int));
static_assert(sizeof(V<>) == sizeof(int));

// What a consteval block in a function template queues names the
// template's parameters, a pack as written; a later block sees what an
// earlier one declared.
template <class... Ts> constexpr int queued() {
  int r = 1;
  consteval {
    queue_injection(^^{ r = int(sizeof...(Ts)) + (int(sizeof(Ts)) + ... + 0); });
  }
  return r;
}
static_assert(queued<int, char>() == 7 && queued<long>() == 9 && queued<>() == 0);
template <class... Ts> constexpr int two_blocks() {
  int r = -1;
  consteval { queue_injection(^^{ int s = (int(sizeof(Ts)) + ... + 0); }); }
  consteval { queue_injection(^^{ s += int(sizeof...(Ts)); r = s; }); }
  return r;
}
static_assert(two_blocks<int, char>() == 7 && two_blocks<>() == 0);
