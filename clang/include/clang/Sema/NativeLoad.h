//===--- NativeLoad.h - Loading a library of native code --------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_NATIVELOAD_H
#define LLVM_CLANG_SEMA_NATIVELOAD_H

#include "llvm/ADT/ArrayRef.h"
#include "llvm/Support/DynamicLibrary.h"
#include <string>

namespace clang {

/// Loads the library of native code at \p Path (absolute), in the compiler
/// or in clang-native-helper; llvm::sys::DynamicLibrary::closeLibrary closes
/// it. On Windows the library and the DLLs it needs are looked for in the
/// default directories (this program's, the system's) and in \p Dirs
/// (-fnative-library-dir=, absolute), for this load only: the process's PATH
/// stays as it is. Elsewhere the libraries it needs are found by their run
/// paths, and \p Dirs is not used.
llvm::sys::DynamicLibrary loadNativeLibrary(const std::string &Path,
                                            llvm::ArrayRef<std::string> Dirs,
                                            std::string *Err);

} // namespace clang

#endif // LLVM_CLANG_SEMA_NATIVELOAD_H
