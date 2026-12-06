//===--- NativeHelper.h - Native calls in a separate process --------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The compiler's side of -fnative-calls=isolated: clang-native-helper, started
// on pipes, loads the libraries and runs the calls (NativeHelperProtocol.h).
// When it dies (native code crashed), the call fails; the next request starts
// a new one and loads the same libraries again.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_NATIVEHELPER_H
#define LLVM_CLANG_SEMA_NATIVEHELPER_H

#include "llvm/ADT/StringRef.h"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace clang {

class NativeHelper {
public:
  /// \p Program: the helper executable.
  explicit NativeHelper(std::string Program);
  ~NativeHelper();

  /// The helper next to this executable (clang, clangd), or empty.
  static std::string find();

  /// Loads \p Path in the helper; its handle, or false with \p Err.
  bool load(llvm::StringRef Path, uint32_t &Handle, std::string &Err);
  /// Calls the entry of the library \p Handle. False with \p Err when the
  /// helper ended or failed (\p Crashed: it ended during the call).
  bool call(uint32_t Handle, llvm::StringRef In, int &Status, std::string &Out,
            std::string &Err, bool &Crashed);

private:
  struct Process;
  bool start(std::string &Err);
  void stop();
  bool request(char Kind, const std::string &Payload, char &ReplyKind,
               std::string &Reply, std::string &Err);

  std::string Program;
  std::unique_ptr<Process> P;
  /// Every library loaded, in order: loaded again in a new helper, so that
  /// the handles stay the same.
  std::vector<std::string> Loaded;
};

} // namespace clang

#endif // LLVM_CLANG_SEMA_NATIVEHELPER_H
