// Spec 12.2 (FIX-DECL-OF-DEFAULT-ARGS): std::meta::decl_of writes the
// default arguments a declaration wrote also while they are not parsed yet:
// in its class (parsed at the end of the class) and those of a decorated
// function outside a class (parsed after its decorators). So
// replace(\(decl_of(r)) { ... }) keeps them, and also the attributes
// ([[nodiscard]]) and 'friend' it writes.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s
#include <meta>
#include <string>
using namespace std::meta;

consteval std::string text(info r) {
  std::string s;
  for (auto t : decl_of(r))
    (s += display_string_of(t)) += ' ';
  return s;
}
consteval decorator_result is_f(info r) {
  if (text(r) != "^^int f ( ^^int x = 3 , ^^int y = g ( 1 , 2 ) ) ")
    throw text(r);
  return keep();
}
consteval decorator_result is_m(info r) {
  if (text(r) != "^^int m ( ^^int x = 4 ) ")
    throw text(r);
  return keep();
}

constexpr int g(int a, int b) { return a + b; }
@is_f int f(int x = 3, int y = g(1, 2));
struct S {
  @is_m int m(int x = 4);
};

consteval decorator_result twice(info r) {
  return replace(^^{ \(decl_of(r)) { return 2 * x; } });
}
@twice constexpr int h(int x = 5) { return x; }
static_assert(h() == 10 && h(1) == 2);
struct T {
  @twice static constexpr int k(int x = 6) { return x; }
};
static_assert(T::k() == 12);

// [[nodiscard]] stays: a discarded call of the replacement warns.
consteval decorator_result one(info r) {
  return replace(^^{ \(decl_of(r)) { return 1; } });
}
[[nodiscard]] @one constexpr int nd() { return 0; }
static_assert(nd() == 1);
void use() {
  nd(); // expected-warning {{ignoring return value of function declared with 'nodiscard' attribute}}
}

// 'friend' stays: the replacement reads a private member.
consteval decorator_result peek(info r) {
  return replace(^^{ \(decl_of(r)) { return u.q + 1; } });
}
struct U {
  @peek friend constexpr int fu(U u) { return 0; }
private:
  int q = 41;
};
static_assert(fu(U{}) == 42);
