// Converted from gcc/testsuite/g++.dg/token-injection/inject-entity-more.C by dg2lit.py
// XFAIL: *
// clang: needs entity tokens that designate their entity where injected tokens are parsed (T1-ENTITY).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2 — more positions of entity tokens: function and variable templates, dependent uses, base class subobjects, namespaces; [:\(r):] keeps working

#include <meta>
#include <type_traits>

template <class T> constexpr T twice(T v) { return v + v; }
template <class T> constexpr int size_of = sizeof(T);
template <class T> struct Box { using type = T; T v; static constexpr int tag = 7; };
template <class T> using Alias = Box<T>;
struct Base { int b; };
struct Derived : Base { int d; };
namespace NS { constexpr int inner = 5; struct In { }; }
namespace NA = NS;
enum class E { one = 1 };
constexpr int forty_two = 42;

consteval {
  // function template and variable template followed by <
  queue_injection(^^{ constexpr int a = \(^^twice)<int>(4); });
  queue_injection(^^{ constexpr int a2 = \(^^twice)(5); });
  queue_injection(^^{ constexpr int b = \(^^size_of)<char>; });

  // alias template; class template as a type and as a nested-name-specifier
  queue_injection(^^{ constexpr \(^^Alias)<int> c{3}; });
  queue_injection(^^{ constexpr int c2 = \(^^Box)<int>::tag; });
  queue_injection(^^{ \(^^Box)<long>::type c3 = 1; });

  // dependent template arguments inside an injected template
  queue_injection(^^{
    template <class T> constexpr int d() { return \(^^Box)<T>::tag; }
    template <class T> constexpr typename \(^^Box)<T>::type d2(T t) { return t; }
    template <class T> constexpr \(^^Box)<T> d3(T t) { return {t}; }
  });

  // base class subobject after `.`, enumerator, namespace and its alias
  auto base = bases_of(^^Derived, std::meta::access_context::unchecked())[0];
  queue_injection(^^{ constexpr int e = Derived{{1}, 2}.\(base).b; });
  queue_injection(^^{ constexpr auto f = \(^^E::one); });
  queue_injection(^^{ constexpr int g = \(^^NS)::inner + \(^^NA)::inner; });
  queue_injection(^^{ using namespace \(^^NS); In in; });

  // the P3294R2 way still works, and so does reflecting the token
  queue_injection(^^{ constexpr int h = [:\(^^forty_two):]; typename [:\(^^int):] h2 = 1; });
  queue_injection(^^{ constexpr auto i = ^^\(^^forty_two); });

  // a type token in other type positions
  queue_injection(^^{
    struct J : \(^^Base) { };
    constexpr int j = sizeof(\(^^long)) + alignof(\(^^char));
    constexpr auto j2 = static_cast<\(^^long)>(1);
    constexpr auto j3 = \(^^long)(2);
    constexpr \(^^int) *j4 = nullptr;
  });
}

static_assert(a == 8 && a2 == 10 && b == 1);
static_assert(std::is_same_v<decltype(c), const Box<int>> && c.v == 3 && c2 == 7);
static_assert(std::is_same_v<decltype(c3), long>);
static_assert(d<int>() == 7 && d2(1.5) == 1.5 && d3(4).v == 4);
static_assert(e == 1 && f == E::one && g == 10);
static_assert(h == 42 && i == ^^forty_two);
static_assert(std::is_base_of_v<Base, J> && j == sizeof(long) + 1);
static_assert(std::is_same_v<decltype(j2), const long> && j3 == 2);
static_assert(std::is_same_v<decltype(j4), int *const>);

// In a class-scope injection the token for the class being defined is its
// name: it can declare a constructor and a destructor.
struct K {
  int i;
  consteval {
    queue_injection(^^{
      constexpr \(^^K)(int x) : i(x) { }
      constexpr ~\(^^K)() { }
      constexpr \(^^K) twice() const { return \(^^K)(2 * i); }
    });
  }
};
static_assert(K(3).twice().i == 6);

// A class-key, enum or typename written before a type token is accepted.
consteval {
  queue_injection(^^{
    constexpr struct \(^^Base) l1{1};
    constexpr enum \(^^E) l2 = \(^^E)::one;
    constexpr typename \(^^long) l3 = 3;
    struct L4 { using enum \(^^E); friend struct \(^^Base); };
    template <class T> constexpr typename \(^^Box<int>)::type l5(T) { return 5; }
  });
}
static_assert(l1.b == 1 && l2 == E::one && l3 == 3 && L4::one == E::one && l5(0) == 5);
