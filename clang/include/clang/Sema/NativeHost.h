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
// one by add_clang_executable), and so do the libraries a program embeds the
// compiler through (libclang, libclang-cpp). Native code, whichever library
// it is in (also one loaded only as a dependency of another), and the
// compiler find the same table, in this order (find(); native_query.h
// __find_host): the executable's (on ELF systems and macOS, any in the
// global scope); else the first loaded module, in load order, that exports
// one (Linux, macOS, Windows). The compiler (in-process calls) and
// clang-native-helper fill it in before they run native code.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_NATIVEHOST_H
#define LLVM_CLANG_SEMA_NATIVEHOST_H

#include <string>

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

/// The table of this process (the order above), or null when no module
/// exports one.
Table *find();

/// The file of the module (executable or library) that holds the compiler.
std::string compilerModulePath();

} // namespace native_host
} // namespace clang

/// The executable's table (NativeHost.cpp).
extern "C" clang::native_host::Table *__gcpp_native_host();

#endif // LLVM_CLANG_SEMA_NATIVEHOST_H
