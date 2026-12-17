// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -Xclang -fdecorators -fsyntax-only -Xclang -verify %s

// Spec 15.1: a class gets members from anywhere queue_injection(scope, tokens)
// may be called. A complete class takes what leaves its layout and meaning
// alone; one still being defined takes anything, right after the member
// being read; one only declared takes nothing.
#include <cstddef>
#include <meta>
using namespace std::meta;

// From a block at namespace scope, into a complete class.
struct F { int x; }; // expected-note {{'F' is complete since its definition}}
consteval {
  queue_injection(^^F, ^^{
    int get() const { return x; }
    static int count;
    struct Inner { int v = 7; };
    using alias = int;
  });
}
int F::count = 3;
static_assert(F::Inner{}.v == 7);
F::alias a = F::count + F{2}.get();

consteval { queue_injection(^^F, ^^{ int y; }); } // expected-error {{cannot add a non-static data member to the complete class 'F'}} expected-note {{in token sequence injected here}}

// From another entity's decorator.
struct G { };
consteval decorator_result into_g(info) {
  queue_injection(^^G, ^^{ static constexpr int from_d = 5; });
  return {};
}
@into_g int unrelated;
static_assert(G::from_d == 5);

// A class that is only declared.
struct H; // expected-note {{'H' has no definition}}
consteval { queue_injection(^^H, ^^{ void f(); }); } // expected-error {{cannot inject declarations into class 'H'}}

// While the class is being defined: right after the member being read,
// anything, data members too (spec 15.1's example).
struct D;
template <class T> constexpr int touch() {
  consteval { queue_injection(^^D, ^^{ int more = 9; }); }
  return 1;
}
struct D {
  static constexpr int k = touch<int>(); // more goes here, before x
  int x;
};
static_assert(offsetof(D, more) == 0 && offsetof(D, x) == sizeof(int));
static_assert(D{}.more == 9);
