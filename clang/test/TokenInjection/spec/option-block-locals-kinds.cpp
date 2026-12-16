// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fcxx-exceptions -fexceptions -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
//
// SWEEP-STUDY-BUGS (siblings of FIX-OPTION-BLOCK-OWN-LOCALS, spec 3a.3 with
// the option): what a plain block in a class template declares for itself
// (lambda parameters, init-captures, range-for, condition and catch
// variables, local enumerators, members of a local class, a generic lambda's
// template parameter) and the same block in a nested class, a member class
// template, a partial specialization and with a pack.
#include <meta>
#include <string_view>
using namespace std::meta;

template <class T> struct Lam {      // a lambda's parameter and init-capture
  consteval {
    auto mk = [](std::string_view n) { return id(n); };
    queue_injection(^^{ constexpr int \(mk("a1"))() const { return 1; } });
    int k = 2;
    auto g = [c = k] { return c; };
    queue_injection(^^{ static constexpr int a2 = \(reflect_constant(g())); });
  }
  constexpr int f() const { return a1() + a2; }
};
static_assert(Lam<int>{}.f() == 3);

template <class T> struct Range {    // a range-for variable over an array
  consteval {
    constexpr std::string_view ns[]{"r1", "r2"};
    for (std::string_view n : ns)
      queue_injection(^^{ static constexpr int \(id(n)) = 1; });
  }
  static constexpr int s = r1 + r2;
};
static_assert(Range<int>::s == 2);

template <class T> struct Cond {     // a condition variable, a catch parameter
  consteval {
    if (const char *n = "c1"; n)
      queue_injection(^^{ static constexpr int \(id(n)) = 4; });
    try { throw 5; } catch (int e) { queue_injection(^^{ static constexpr int c2 = \(reflect_constant(e)); }); }
  }
  static constexpr int s = c1 + c2;
};
static_assert(Cond<int>::s == 9);

template <class T> struct Enum {     // an enumerator of a local enum
  consteval {
    enum K { k0 = 6 };
    queue_injection(^^{ static constexpr int e1 = \(reflect_constant(int(k0))); });
    enum class C { c = 7 };
    queue_injection(^^{ static constexpr int e2 = \(reflect_constant(int(C::c))); });
  }
  static constexpr int s = e1 + e2;
};
static_assert(Enum<int>::s == 13);

template <class T> struct Member {   // a member and a member function of a local class
  consteval {
    struct P { int v; constexpr int w() const { return 3; } };
    P p{8};
    queue_injection(^^{ static constexpr int m1 = \(reflect_constant(p.v + p.w())); });
  }
  static constexpr int s = m1;
};
static_assert(Member<int>::s == 11);

template <class T> struct Generic {  // a generic lambda's template parameter
  consteval {
    auto sz = []<class U>(U) { return sizeof(U); };
    queue_injection(^^{ static constexpr int g1 = \(reflect_constant(int(sz(short{})))); });
  }
  static constexpr int s = g1;
};
static_assert(Generic<int>::s == 2);

template <class T> struct Uses {     // the block's T and its own local together
  consteval {
    int n = sizeof(T);
    queue_injection(^^{ static constexpr int u1 = \(reflect_constant(n)); });
  }
  static constexpr int s = u1;
};
static_assert(Uses<long>::s == 8);
template <class T> struct Outer {
  struct In {                          // a nested class of a class template
    consteval { for (int i = 0; i < 1; ++i) queue_injection(^^{ constexpr int foo() const { return 1; } }); }
    constexpr int f() const { return foo(); }
  };
  template <class U> struct MT {       // a member class template
    consteval { for (int i = 0; i < 1; ++i) queue_injection(^^{ constexpr int bar() const { return 2; } }); }
    constexpr int f() const { return bar(); }
  };
};
static_assert(Outer<int>::In{}.f() == 1 && Outer<int>::MT<char>{}.f() == 2);

template <class T, class U> struct P { };
template <class T> struct P<T, int> {  // a partial specialization
  consteval { for (int i = 0; i < 1; ++i) queue_injection(^^{ constexpr int baz() const { return 3; } }); }
  constexpr int f() const { return baz(); }
};
static_assert(P<long, int>{}.f() == 3);

template <class... Ts> struct Pack {   // a pack and the block's own loop
  consteval {
    int i = 0;
    for (info t : {^^Ts...})
      queue_injection(^^{ static constexpr int \(id("p", i++)) = \(reflect_constant(int(size_of(t)))); });
  }
  static constexpr int s = p0 + p1;
};
static_assert(Pack<char, int>::s == 5);
