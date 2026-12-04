//===--- SemaNativeMacro.h - Calls of native metafunctions ------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
/// \file
/// One call of a native metafunction (token injection, std::meta::native_call)
/// through the structured interface of <token_injection_native.h>: the
/// function sees token sequences, tokens and reflections as handles into a
/// table that lives for the call, strings the compiler owns for the call, and
/// the tin_api table of callbacks.
///
/// The callbacks are plain C function pointers without a context argument,
/// so they reach the session through a thread-local "current session",
/// saved and restored around each call (a native function may cause another
/// native call through invoke).
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_SEMANATIVEMACRO_H
#define LLVM_CLANG_SEMA_SEMANATIVEMACRO_H

#include "clang/AST/TokenInjectionSema.h"
#include "clang/Basic/Diagnostic.h"
#include "clang/Basic/LLVM.h"
#include "clang/Basic/SourceLocation.h"
#include "clang/Lex/Token.h"
#include "llvm/Support/Allocator.h"
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

struct tin_api;

namespace clang {

class ASTContext;
class FunctionDecl;
class Preprocessor;
class TokenSequence;

class NativeMacroSession {
public:
  NativeMacroSession(Preprocessor &PP, ASTContext &Ctx, SourceLocation CallLoc);
  ~NativeMacroSession();
  NativeMacroSession(const NativeMacroSession &) = delete;
  NativeMacroSession &operator=(const NativeMacroSession &) = delete;

  /// How a structured call ended (callStructured), as in the GCC
  /// implementation.
  enum class Outcome {
    /// Result is the sequence the function built (the empty one for the
    /// result handle 0).
    Success,
    /// Message is the failure to throw: the function's own (ok == 0; "the
    /// native function reported a failure" without one), else the message
    /// of the first error reported during the call (error_at, or any other
    /// error of the compiler).
    Failure,
    /// The function used an invalid handle; Message describes the first one.
    /// An error of the program, whatever the function returned.
    InvalidHandle,
    /// The function returned ok with a result handle that is not a sequence;
    /// Message is the handle.
    BadResult,
  };

  /// Calls the structured native function \p Fn with \p Args. The
  /// diagnostics of the call are held while it runs (DiagnosticCheckpoint)
  /// and reported before this returns.
  Outcome callStructured(void *Fn, const TokenSequence *Args,
                         const TokenSequence *&Result, std::string &Message);

  /// The table every structured native function gets.
  static const tin_api *api();

  /// The session of the native call running on this thread.
  static NativeMacroSession &current();

  // The implementation of the callbacks (SemaNativeMacroSession.cpp).
  enum class Kind : uint8_t { Sequence, Token, Info, Array, List };

  /// An element of a list (TIN_VALUE_LIST, NAT-WIRE): a tin_value as the
  /// session keeps it, with its handles into this session and a string the
  /// session owns.
  struct ListElement {
    uint32_t Kind = 0;
    uint32_t Handle = 0;
    int64_t I = 0;
    uint64_t U = 0;
    double D = 0;
    const char *S = nullptr;
  };
  uint32_t addSequence(const TokenSequence *Seq);
  uint32_t addToken(const Token &Tok);
  /// The handle of \p R: one per reflection within a call (equal
  /// reflections get the same handle, as in the GCC implementation).
  uint32_t addInfo(ReflectionValue R);
  uint32_t addArray(std::vector<ReflectionValue> Infos);
  std::vector<ReflectionValue> *array(uint32_t H, const char *Fn);
  uint32_t addList(std::vector<ListElement> Elements = {});
  std::vector<ListElement> *list(uint32_t H, const char *Fn);
  /// The entry behind \p H if it has that kind; null after recording the
  /// misuse in the callback \p Fn. The pointer is valid until the next
  /// handle is made.
  const TokenSequence **sequence(uint32_t H, const char *Fn);
  const Token *token(uint32_t H, const char *Fn);
  const ReflectionValue *info(uint32_t H, const char *Fn);
  /// A NUL-terminated copy of \p S that lives until the call returns.
  const char *ownString(StringRef S);
  /// Records a failure with the meaning of std::meta (the call goes on);
  /// returns false.
  bool failMeta(const Twine &Why);
  /// Records a misuse of the interface (the call fails when the function
  /// returns); returns false.
  bool failMisuse(const Twine &Why);
  /// error_at, warning_at, note_at: reports \p Msg with \p Level at the
  /// token \p T where it was written in a source file, otherwise (a token
  /// made by seq_append_text, tokenize, a bound token) at the call. False for
  /// a misused handle.
  bool diagnoseAt(uint32_t T, const char *Msg, DiagnosticsEngine::Level Level,
                  const char *Fn);
  const char *lastError() const {
    return LastError ? LastError->c_str() : nullptr;
  }
  Preprocessor &getPreprocessor() { return PP; }
  SourceLocation getCallLoc() const { return CallLoc; }
  /// What answers the reflection questions: the evaluation of the
  /// native_call; null for a call without one (the test builtins).
  void setQueries(NativeReflectionQueries *Q) { Queries = Q; }
  NativeReflectionQueries *getQueries() const { return Queries; }
  ASTContext &getASTContext() { return Ctx; }

private:
  struct Entry {
    Kind K;
    /// Sequence: the current value (appends replace it).
    const TokenSequence *Seq = nullptr;
    /// Token.
    Token Tok;
    /// Info.
    ReflectionValue Info;
    /// Array.
    std::vector<ReflectionValue> Infos;
    /// List.
    std::vector<ListElement> List;
  };

  Preprocessor &PP;
  ASTContext &Ctx;
  SourceLocation CallLoc;
  NativeMacroSession *Previous;
  /// Handle H is Entries[H - 1]; 0 is never a handle.
  std::vector<Entry> Entries;
  llvm::BumpPtrAllocator Strings;
  std::optional<std::string> LastError;
  std::optional<std::string> Misuse;
  NativeReflectionQueries *Queries = nullptr;
};

} // namespace clang

#endif // LLVM_CLANG_SEMA_SEMANATIVEMACRO_H
