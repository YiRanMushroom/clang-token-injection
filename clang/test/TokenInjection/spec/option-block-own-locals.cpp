// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -verify %s
// expected-no-diagnostics

// Spec 3a.3 with the option: code after a plain block in a class template
// sees what it injected, also when the block has variables of its own (a
// loop's variable, a local the tokens interpolate): they are instantiated
// with the block, so it runs where its member list is read.
#include <meta>
template <class T>
struct Loop {
  consteval { for (int i = 0; i < 1; ++i) std::meta::queue_injection(^^{ constexpr int foo(int a) const; }); }
  constexpr int f() const { return foo(1); }
};
template <class T> constexpr int Loop<T>::foo(int a) const { return a; }
static_assert(Loop<int>{}.f() == 1);

template <class T>
struct Local {
  consteval {
    const char *n = "bar";
    std::meta::queue_injection(^^{ constexpr int \(std::meta::id(n))(int a) const; });
  }
  constexpr int f() const { return bar(2); }
};
template <class T> constexpr int Local<T>::bar(int a) const { return a; }
static_assert(Local<long>{}.f() == 2);

template <class T>
struct Both {
  consteval {
    struct P { const char *name; int v; };
    P ps[] = {{"x", 1}, {"y", 2}};
    for (P p : ps)
      std::meta::queue_injection(^^{ static constexpr int \(std::meta::id(p.name)) = \(std::meta::reflect_constant(p.v)); });
  }
  static constexpr int sum = x + y;
};
static_assert(Both<int>::sum == 3);
