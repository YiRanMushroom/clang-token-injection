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

/// The interface of a native function, by its declared signature.
enum class NativeInterface {
  None,
  /// std::meta::native_result fn(const char *) (or tin_result).
  Text,
  /// tin_result fn(const tin_api *, tin_seq, tin_seq *).
  Structured,
};

/// The interface \p FD has, as the GCC implementation decides it: the result
/// type is std::meta::native_result or ::tin_result, and the parameters are
/// (const char *) or (const ::tin_api *, uint32, uint32 *).
NativeInterface getNativeInterface(const FunctionDecl *FD);

/// Lexes \p Text (no preprocessing) into \p Out: identifiers are looked up
/// (keywords get their kind), literals point into a buffer the
/// SourceManager owns. \p Name names the buffer.
void lexNativeText(Preprocessor &PP, StringRef Text, StringRef Name,
                   SmallVectorImpl<Token> &Out);

class NativeMacroSession {
public:
  NativeMacroSession(Preprocessor &PP, ASTContext &Ctx, SourceLocation CallLoc);
  ~NativeMacroSession();
  NativeMacroSession(const NativeMacroSession &) = delete;
  NativeMacroSession &operator=(const NativeMacroSession &) = delete;

  /// Calls the structured native function \p Fn with \p Args. True and the
  /// sequence it built in \p Result on success; false with the message in
  /// \p Message: the first misuse of a handle during the call (which fails
  /// the call even if the function returned ok), else the function's own
  /// (ok == 0), else the message of the first error reported during the
  /// call (error_at, or any other error of the compiler), which fails the
  /// call as well. The diagnostics of the call are held while it runs
  /// (DiagnosticCheckpoint) and reported before this returns.
  bool callStructured(void *Fn, const TokenSequence *Args,
                      const TokenSequence *&Result, std::string &Message);

  /// The table every structured native function gets.
  static const tin_api *api();

  /// The session of the native call running on this thread.
  static NativeMacroSession &current();

  // The implementation of the callbacks (SemaNativeMacroSession.cpp).
  enum class Kind : uint8_t { Sequence, Token, Info };
  uint32_t addSequence(const TokenSequence *Seq);
  uint32_t addToken(const Token &Tok);
  /// The entry behind \p H if it has that kind; null after recording the
  /// misuse in the callback \p Fn. The pointer is valid until the next
  /// handle is made.
  const TokenSequence **sequence(uint32_t H, const char *Fn);
  const Token *token(uint32_t H, const char *Fn);
  /// Records the misuse of \p H as a reflection (none crosses yet); false.
  bool info(uint32_t H, const char *Fn);
  /// A NUL-terminated copy of \p S that lives until the call returns.
  const char *ownString(StringRef S);
  /// Records a failure with the meaning of std::meta (the call goes on);
  /// returns false.
  bool failMeta(const Twine &Why);
  /// Records a misuse of the interface (the call fails when the function
  /// returns); returns false.
  bool failMisuse(const Twine &Why);
  /// error_at, warning_at, note_at: reports \p Msg with \p Level at the
  /// token \p T, where it was written; a token without a place in the
  /// source (made by seq_append_text) at the call. False for a misused
  /// handle.
  bool diagnoseAt(uint32_t T, const char *Msg, DiagnosticsEngine::Level Level,
                  const char *Fn);
  const char *lastError() const {
    return LastError ? LastError->c_str() : nullptr;
  }
  Preprocessor &getPreprocessor() { return PP; }
  ASTContext &getASTContext() { return Ctx; }

private:
  struct Entry {
    Kind K;
    /// Sequence: the current value (appends replace it).
    const TokenSequence *Seq = nullptr;
    /// Token.
    Token Tok;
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
};

} // namespace clang

#endif // LLVM_CLANG_SEMA_SEMANATIVEMACRO_H
