//===----------------------------------------------------------------------===//
//
// Copyright 2024 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
//
// Consteval blocks (P3289) with reflection enabled, in both evaluators. The
// empty_cases and non_empty_cases sections are adapted from
// bloomberg/clang-p2996, branch p2996, commit 562409c7942,
// clang/test/Reflection/cxx2c-consteval-blocks.cpp; the rest is new.

                          // ===========
                          // empty_cases
                          // ===========

namespace empty_cases {

consteval { }

struct S {
  consteval { }
};

class C {
  consteval { }
};

union U {
  consteval { }
};

void fn() {
  consteval { }
}

template <typename>
class TCls {
  consteval { }
};

template <typename>
void TFn() {
  consteval { }
}

}  // namespace empty_cases

                               // ===============
                               // non_empty_cases
                               // ===============

namespace non_empty_cases {

consteval void fn() {}
struct S1 {
  static consteval void memfn() {}
};
struct S2 {
  static consteval void memfn() {}
};

consteval {
  fn();
  S1::memfn();
}

struct S {
  consteval {
    fn();
    S1::memfn();
  }
};

template <typename... Ts>
struct TCls {
  consteval {
    (Ts::memfn(), ...);
  }
};

TCls<S1, S2> tcls;

}  // namespace non_empty_cases

                               // ==============
                               // with_reflection
                               // ==============

namespace with_reflection {

using info = decltype(^^int);

consteval {
  static_assert(^^int != ^^char);
  constexpr info r = ^^int;
  static_assert(__builtin_meta_is_type(r));
}

// A class-scope block sees the class and the members declared before it.
struct S {
  int m;
  consteval {
    static_assert(^^S != ^^int);
    static_assert(^^S::m != info{});
  }
};

// Blocks in templates are evaluated at instantiation, with the arguments.
template <typename T>
struct Checked {
  consteval {
    if (!__builtin_meta_is_type(^^T))
      throw 0;
  }
};
Checked<int> checked;

template <typename T>
void checked_fn() {
  consteval {
    static_assert(^^T == ^^long);
  }
}
template void checked_fn<long>();

// The evaluation of a block is language-mandated: metafunctions that need
// semantic analysis are available in it.
consteval { (void)__builtin_meta_test_requires_sema(); }
struct WithSema {
  consteval { (void)__builtin_meta_test_requires_sema(); }
};
template <typename>
struct TWithSema {
  consteval { (void)__builtin_meta_test_requires_sema(); }
};
TWithSema<int> twithsema;

}  // namespace with_reflection

                               // ======
                               // errors
                               // ======

namespace errors {

void runtime_fn(); // expected-note 2 {{declared here}}

consteval { // expected-error {{could not evaluate consteval block}}
  runtime_fn(); // expected-note {{non-constexpr function 'runtime_fn' cannot be used in a constant expression}}
}

template <typename T>
struct Bad {
  consteval { // expected-error {{could not evaluate consteval block}}
    runtime_fn(); // expected-note {{non-constexpr function 'runtime_fn' cannot be used in a constant expression}}
  }
};
Bad<int> bad; // expected-note {{in instantiation of template class 'errors::Bad<int>' requested here}}

consteval { return 1; } // expected-error {{consteval block should not return a value}}

}  // namespace errors
