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
// a new one and loads the same libraries again. The helper ends by itself
// when this process ends; a tool that abandons a parse (clangd) has the
// helper killed through setInterruptCheck.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_NATIVEHELPER_H
#define LLVM_CLANG_SEMA_NATIVEHELPER_H

#include "llvm/ADT/StringRef.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace clang {

class NativeHelper {
public:
  /// Why a request failed.
  struct Failure {
    enum KindTy {
      /// A library could not be loaded (in the helper, or the helper could
      /// not start for it): as in-process loading, Library and Message.
      Load,
      /// The helper ended during the call (the native code crashed or
      /// exited).
      Crashed,
      /// The interrupt check said to stop: the helper was killed.
      Interrupted,
      /// Anything else: Message.
      Other
    } Kind = Other;
    std::string Library, Message;
  };

  /// \p Program: the helper executable; \p LibraryDirs: where the libraries
  /// it loads find theirs (loadNativeLibrary).
  NativeHelper(std::string Program, std::vector<std::string> LibraryDirs);
  ~NativeHelper();

  /// Where the helper is looked for: next to this executable (clang, clangd).
  static std::string path();
  /// path() if the helper is there, or empty.
  static std::string find();

  /// Checked while a request waits for the helper. When it returns true, the
  /// helper is killed and the request fails (Failure::Interrupted): a tool
  /// that abandons a parse (clangd) sets it, so that native code that never
  /// returns does not keep the parse. Set once, before any parse.
  static void setInterruptCheck(std::function<bool()> Check);

  /// Loads \p Path in the helper; its handle, or false with \p F.
  bool load(llvm::StringRef Path, uint32_t &Handle, Failure &F);
  /// Calls the entry of the library \p Handle; false with \p F.
  /// Answers a query of native code during a call (std::meta::native): the
  /// status and the answer.
  using AskFn = std::function<int(llvm::StringRef Query, std::string &Answer)>;
  bool call(uint32_t Handle, llvm::StringRef In, int &Status, std::string &Out,
            Failure &F, const AskFn &Ask = AskFn());

private:
  struct Process;
  bool start(llvm::StringRef ForLibrary, Failure &F);
  void stop(bool Kill = false);
  bool request(char Kind, const std::string &Payload, llvm::StringRef Library,
               char &ReplyKind, std::string &Reply, Failure &F);

  std::string Program;
  std::vector<std::string> LibraryDirs;
  std::unique_ptr<Process> P;
  /// Every library loaded, in order: loaded again in a new helper, so that
  /// the handles stay the same.
  std::vector<std::string> Loaded;
};

} // namespace clang

#endif // LLVM_CLANG_SEMA_NATIVEHELPER_H
