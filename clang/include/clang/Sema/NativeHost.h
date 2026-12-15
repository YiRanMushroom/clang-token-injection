//===--- NativeHost.h - The host native code asks the compiler through ----===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// std::meta::native (recon/spec/behavior.md 4.4): native code asks the
// compiler through the host table of the process it runs in. Every clang
// executable exports it as __gcpp_native_host (NativeHost.cpp, added to each
// one by add_clang_executable); native code finds it in the executable
// (native_query.h), whichever library it is in, also one loaded only as a
// dependency of another. The compiler (in-process calls) and
// clang-native-helper fill it in before they run native code.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_NATIVEHOST_H
#define LLVM_CLANG_SEMA_NATIVEHOST_H

namespace clang {
namespace native_host {

/// A query: its serialization in, the answer out (allocated by the host,
/// released with Free); 0 for an answer, nonzero for a failure.
using QueryFn = int (*)(const char *, unsigned long long, char **,
                        unsigned long long *);
using FreeFn = void (*)(char *);

/// The layout native_query.h reads.
struct Table {
  QueryFn Query;
  FreeFn Free;
};

/// The table of this process's executable, or null when it exports none
/// (the compiler embedded in a program that is no clang executable).
Table *find();

} // namespace native_host
} // namespace clang

/// The executable's table (NativeHost.cpp).
extern "C" clang::native_host::Table *__gcpp_native_host();

#endif // LLVM_CLANG_SEMA_NATIVEHOST_H
