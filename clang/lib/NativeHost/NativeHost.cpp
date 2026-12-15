//===--- NativeHost.cpp - The host table every clang executable exports ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Compiled into every clang executable (add_clang_executable, the object
// library clangNativeHost), not into a library: native code finds the table
// in the executable (NativeHost.h).
//
//===----------------------------------------------------------------------===//

#include "clang/Sema/NativeHost.h"

#ifdef _WIN32
#define CLANG_NATIVE_HOST_EXPORT __declspec(dllexport)
#else
#define CLANG_NATIVE_HOST_EXPORT __attribute__((visibility("default")))
#endif

extern "C" CLANG_NATIVE_HOST_EXPORT clang::native_host::Table *
__gcpp_native_host() {
  static clang::native_host::Table T{};
  return &T;
}
