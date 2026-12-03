//===----------------------------------------------------------------------===//
//
// Copyright 2025 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Copied from bloomberg/clang-p2996@562409c7942 (libcxx/test/std/experimental/reflection/p4033-define-unscoped-enum.verify.cpp) for R4:
// only the directives below are ours. Compile-time checks only (-fsyntax-only);
// main() is not run.
// XFAIL: *
// R4 (out of scope): P4033 (define_enum)
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Wno-deprecated-declarations -Xclang -verify %s


#include <meta>

using namespace std::meta;

               // ======================================
               // define_enum rejects an unscoped enum
               // ======================================

namespace define_enum_rejects_unscoped {

enum PlainEnum : int;
consteval {  // expected-error {{consteval block must be a constant expression}}
  define_enum(^^PlainEnum, {  // expected-note {{is not a scoped enumeration type}}
    enumerator_spec({.name = "A"}),
  });
}

}  // namespace define_enum_rejects_unscoped


          // ==============================================
          // define_unscoped_enum rejects a scoped enum
          // ==============================================

namespace define_unscoped_enum_rejects_scoped {

enum class ScopedEnum : int;
consteval {  // expected-error {{consteval block must be a constant expression}}
  define_unscoped_enum(^^ScopedEnum, {  // expected-note {{is not an unscoped enumeration type}}
    enumerator_spec({.name = "A"}),
  });
}

}  // namespace define_unscoped_enum_rejects_scoped

int main() {
  return 0;
}
