// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec 1.6: token reflections.
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

int compute(int x, int y = 10) { int r = x * y; return r + 1; }
static_assert(default_argument_of(parameters_of(^^compute)[1]) == ^^{ 10 });
constexpr auto e0 = default_argument_of(parameters_of(^^compute)[0]);                 // expected-error {{}}
static_assert(body_tokens_of(function_body_of(^^compute)) == ^^{ { int r = x * y; return r + 1; } });
struct D { int a = 5; D() : a(1) { } void h(); void g() = delete; };
static_assert(default_initializer_of(^^D::a) == ^^{ 5 });
constexpr auto e1 = function_body_of(^^D::h);        // expected-error {{}}
constexpr auto e2 = function_body_of(^^D::g);        // expected-error {{}}

struct E {
  int f() { return 1; }
  consteval { auto b = function_body_of(^^E::f); }
  consteval { auto c = function_body_of(^^E::g); }   // expected-error {{no member named}} expected-error {{could not evaluate}}
  int g() { return 2; }
};

template <class T> T twice(T t) { return t + t; }
static_assert(body_tokens_of(function_body_of(^^twice<int>)) == ^^{ { return t + t; } });

struct Base { constexpr Base(int) { } };
struct W : Base {
  int a; int b;
  constexpr W(int x) : Base(x), a(x + 1), b{2} { run(); }
  constexpr void run() { }
};
consteval info w_ctor() {
  for (info m : members_of(^^W, access_context::unchecked()))
    if (is_constructor(m) && parameters_of(m).size() == 1 &&
        type_of(parameters_of(m)[0]) == ^^int)
      return m;
  throw 0;
}
constexpr info body = function_body_of(w_ctor());
consteval {
  auto inits = member_initializers_of(body);
  if (inits.size() != 3) throw 1;
  if (inits[0].first != ^^Base || inits[0].second != ^^{ (x) }) throw 2;
  if (inits[1].first != ^^W::a || inits[1].second != ^^{ (x + 1) }) throw 3;
  if (inits[2].first != ^^W::b || inits[2].second != ^^{ {2} }) throw 4;
}
static_assert(body_tokens_of(body) == ^^{ { run(); } });
static_assert(member_initializers_of(function_body_of(^^compute)).empty());
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
