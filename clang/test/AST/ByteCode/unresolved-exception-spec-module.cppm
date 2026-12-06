// The bytecode interpreter has no Sema to resolve an exception specification.
// In code generated from a module file, a destructor selected among constrained
// destructors can still have an unresolved one: the interpreter takes it as
// "may throw" instead of asserting in FunctionProtoType::canThrow.
//
// RUN: rm -rf %t && mkdir %t
// RUN: %clang_cc1 -triple x86_64-linux-gnu -std=c++26 -fcxx-exceptions -fexceptions \
// RUN:   -emit-module-interface %s -o %t/m.pcm
// RUN: %clang_cc1 -triple x86_64-linux-gnu -std=c++26 -fcxx-exceptions -fexceptions \
// RUN:   -emit-llvm %t/m.pcm -o - | FileCheck %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++26 -fcxx-exceptions -fexceptions \
// RUN:   -emit-module-interface %s -o %t/m-ms.pcm
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++26 -fcxx-exceptions -fexceptions \
// RUN:   -emit-llvm %t/m-ms.pcm -o - | FileCheck %s

// CHECK: define {{.*}}f{{.*}}(

export module m;
struct S { S(const char*); S(const S&); ~S(); };
template<class E> struct unexp { E e; constexpr unexp(E x) : e(x) {} };
template<class E> unexp(E) -> unexp<E>;
template<class T, class E> struct X {
  union { T t; E e; };
  bool has;
  template<class U> constexpr X(const unexp<U> &u) : e(u.e), has(false) {}
  constexpr X(T v) : t(v), has(true) {}
  constexpr ~X() requires (__is_trivially_destructible(T) && __is_trivially_destructible(E)) = default;
  constexpr ~X() { if (!has) e.~E(); }
};
export X<double, S> f(bool b) { if (b) return unexp("empty"); return 1.0; }
