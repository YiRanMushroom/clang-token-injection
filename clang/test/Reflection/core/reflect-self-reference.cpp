//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// A reflection is a reference to an entity: AST visitors must not descend
// into the reflected declaration, which may contain the reflection itself, or
// constructs that are only diagnosed in the context of the visitor. Template
// names are traversed: they may be unexpanded packs.
//
// Adapted from XRay3D/clang-p2996, branch p3294-token-injection, commit
// 62add60fc2a (clang/test/Reflection/reflect-self-reference.cpp): RUN line,
// template-template pack cases added.
//
// RUN: %clang_cc1 %s -std=c++26 -freflection -fsyntax-only -verify -fexperimental-new-constant-interpreter

using info = decltype(^^int);

// Reflecting the enclosing entity.

int f() {
  constexpr info r = ^^f;
  static_assert(r == ^^f);
  return 0;
}

struct S {
  static constexpr info self = ^^S;
  void m() { constexpr info r = ^^S::m; }
  static_assert(self == ^^S);
};

namespace ns {
constexpr info self = ^^ns;
} // namespace ns

template <typename... Ts>
struct Pack {
  static constexpr int n = sizeof...(Ts);
  void m() { constexpr info r = ^^Pack; }
};
static_assert(Pack<int, long>::n == 2);

// A label in the reflected function is not a label of the expansion body.
int g() {
label:
  return 0;
}

consteval int h() {
  int n = 0;
  template for (constexpr int i : {1, 2}) {
    constexpr info r = ^^g;
    n += i;
  }
  return n;
}
static_assert(h() == 3);

// Template names are traversed: a template template parameter pack is found.
template <class> struct A {};
template <class> struct B {};

template <template <class> class... TT>
consteval int count() {
  info rs[] = {^^TT...};
  return sizeof(rs) / sizeof(info);
}
static_assert(count<A, B>() == 2);

template <template <class> class... TT>
consteval info unexpanded() {
  return ^^TT; // expected-error {{expression contains unexpanded parameter pack 'TT'}}
}
