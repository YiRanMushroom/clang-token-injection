// Injection at template instantiation (T3-INST): a consteval block of a
// template is evaluated once per instantiation, and what it injects is parsed
// there as non-dependent code, with the template parameter names bound to the
// arguments (GCC M6).
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-new-constant-interpreter -fsyntax-only -verify=expected,def %s
// RUN: not %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-new-constant-interpreter -ast-dump -ast-dump-filter tmplDump %s | FileCheck %s

#include <meta>

// Class templates: members of each specialization; type and non-type
// parameters are bound; members of the specialization are in scope; the
// late-parsed parts (bodies, default member initializers) are parsed at the
// completion of the specialization.
template <class T, int N> struct Box {
  T value;
  consteval {
    queue_injection(^^{
      constexpr T get() const { return value + N; }
      static constexpr int size = sizeof(T) * N;
      T extra = N;
      using type = T;
    });
  }
};
static_assert(Box<int, 2>{40}.get() == 42);
static_assert(Box<char, 3>::size == 3 && Box<long, 1>::size == sizeof(long));
static_assert(Box<int, 7>{}.extra == 7);
static_assert(__is_same(Box<short, 1>::type, short));

// A non-type parameter is a prvalue, as in the template.
template <int N> struct NotObject {
  consteval { queue_injection(^^{ static constexpr const int *p = &N; }); } // expected-error {{cannot take the address of an rvalue of type 'int'}} expected-note {{in token sequence injected here}}
};
NotObject<1> notObject; // expected-note {{in instantiation of template class 'NotObject<1>' requested here}}

// A member class of a class template; the enclosing template's parameters
// are bound.
template <class T> struct Outer {
  struct Inner {
    consteval { queue_injection(^^{ static constexpr int k = sizeof(T); }); }
  };
};
static_assert(Outer<double>::Inner::k == sizeof(double));

// Two queued injections of one block, in order.
template <class T> struct Imm {
  consteval {
    queue_injection(^^{ static constexpr int k = sizeof(T); });
    queue_injection(^^{ static constexpr int k2 = k * 2; });
  }
};
static_assert(Imm<int>::k2 == 2 * sizeof(int));

// Into a namespace.
namespace N {}
template <int I> struct ToNs {
  consteval { queue_injection(^^N, ^^{ constexpr int \(std::meta::id("v", I)) = \(std::meta::reflect_constant(I)) * 10; }); }
};
ToNs<4> toNs4;
static_assert(N::v4 == 40);

// Function templates: statements of the instantiated function. Locals and
// parameters before the block are visible; what one block injects is visible
// to what later blocks inject.
template <class T> constexpr T scaled(T v) {
  T base = 1;
  consteval { queue_injection(^^{ T factor = 3; }); }
  consteval { queue_injection(^^{ return (v + base) * factor; }); }
}
static_assert(scaled(2) == 9);
static_assert(scaled(1.5) == 7.5);

template <int N> constexpr int unrolled(int x) {
  int acc = 0;
  consteval {
    for (int i = 0; i < N; ++i)
      queue_injection(^^{ acc += x * \(std::meta::reflect_constant(i + 1)); });
  }
  return acc;
}
static_assert(unrolled<0>(5) == 0 && unrolled<3>(5) == 30);

// In a nested block, as a substatement, and with break/continue of the
// enclosing loop.
template <class T> constexpr int loops(int n) {
  int sum = 0;
  for (int i = 0; i < n; ++i) {
    if (i == 1) consteval { queue_injection(^^{ continue; }); }
    consteval { queue_injection(^^{ if (i == 4) break; }); }
    sum += i * sizeof(T);
  }
  return sum;
}
static_assert(loops<char>(10) == 0 + 2 + 3);

// After a case label: the statements are the case's statement.
template <class T> constexpr int afterCase(int n) {
  int r = 0;
  for (int i = 0; i < n; ++i) {
    switch (i) {
    case 0:
      consteval { queue_injection(^^{ r += 1; break; }); }
    case 1:
      consteval { std::meta::queue_injection(^^{ r += 10; continue; }); }
    default:
      r += 100;
    }
    r += 1000;
  }
  return r;
}
static_assert(afterCase<int>(3) == 2111);

// A local of a nested block shadows what was injected into an enclosing
// block; what was injected into the nested block shadows the enclosing one.
template <class T> constexpr int shadow() {
  consteval { queue_injection(^^{ T x = 1; T y = 10; }); }
  int r = 0;
  {
    T x = 2;
    consteval { queue_injection(^^{ r += x; }); }
    {
      consteval { queue_injection(^^{ T y = 20; }); }
      consteval { queue_injection(^^{ r += x * y; }); }
    }
    consteval { queue_injection(^^{ r += y; }); }
  }
  consteval { queue_injection(^^{ return r + x; }); }
}
static_assert(shadow<int>() == 2 + 40 + 10 + 1);

// A member template injected into a specialization is its own pattern: its
// parameters are at depth 0 and nothing of the class template is substituted
// into it (a type-constraint invents a parameter one level below).
template <class A, class B> concept same = __is_same(A, B);
template <class I> struct OwnPattern {
  consteval { queue_injection(^^{
    template <class T> static consteval bool ok() {
      return requires { { T() } -> same<T>; } && sizeof(T) == 4;
    }
  }); }
};
static_assert(OwnPattern<char>::ok<int>());

// Blocks in a function template, one after the other.
template <class T> constexpr T imm(T v) {
  consteval { queue_injection(^^{ T w = v * 3; }); }
  consteval { queue_injection(^^{ return w + 1; }); }
}
static_assert(imm(2) == 7);

// A generic lambda in a function template: the placeholder survives the
// instantiation of the function and is parsed with the lambda's.
template <class T> constexpr int genericLambda() {
  auto l = [](auto u) {
    consteval { queue_injection(^^{ return sizeof(T) + sizeof(u); }); }
  };
  return l(short());
}
static_assert(genericLambda<int>() == sizeof(int) + sizeof(short));

// The template's own code cannot name what is injected (it is looked up at
// the definition).
template <class T> int notVisible() {
  consteval { queue_injection(^^{ int factor = 3; }); }
  return factor; // def-error {{use of undeclared identifier 'factor'}}
}

// Errors in injected tokens: once per instantiation, with the context.
template <class T> struct Bad {
  consteval { queue_injection(^^{ T::nope x; }); } // expected-error 2 {{}} expected-note 2 {{in token sequence injected here}}
};
Bad<int> bad1; // expected-note {{in instantiation of}}
Bad<char> bad2; // expected-note {{in instantiation of}}

// The placeholder in the pattern.
template <class T> void tmplDump(T t) {
  int local = 0;
  consteval { queue_injection(^^{ (void)(t + local); }); }
}
// CHECK: FunctionTemplateDecl {{.*}} tmplDump
// CHECK: InjectedTokensStmt {{.*}} statements
// CHECK-SAME: template-parameter TemplateTypeParm 0x{{[0-9a-f]+}} 'T'
// CHECK-SAME: local ParmVar {{.*}} 't'
// CHECK-SAME: local Var {{.*}} 'local'
// CHECK-NEXT: DeclStmt
// CHECK-NEXT: ConstevalBlockDecl
// With -fexperimental-macro-support (a body read at the instantiation, in order, sees what a block declares: spec 3a.2):
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
