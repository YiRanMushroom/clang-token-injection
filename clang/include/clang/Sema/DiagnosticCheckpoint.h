//===--- DiagnosticCheckpoint.h - Diagnostics since a checkpoint -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
/// \file
/// Diagnostics since a checkpoint (token injection): while a checkpoint is
/// open, the diagnostics reported to a DiagnosticsEngine, from any part of
/// the compiler (lexer, parser, Sema), are held instead of reaching its
/// consumer. Closing the checkpoint releases them (they reach the consumer
/// in order, as if never held) or drops them (they never appear, and the
/// engine's error state is as it was at the checkpoint: hasErrorOccurred(),
/// the error and warning counts, DiagnosticErrorTrap).
///
/// Users: the effect journal of an evaluation (a parse undone with its
/// frame), a native call whose error_at diagnostics become its failure
/// message.
///
/// Checkpoints nest: what an inner checkpoint releases is held by the outer
/// one. They must be closed in reverse order of opening.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_DIAGNOSTICCHECKPOINT_H
#define LLVM_CLANG_SEMA_DIAGNOSTICCHECKPOINT_H

#include "clang/Basic/Diagnostic.h"
#include "llvm/ADT/ArrayRef.h"
#include <memory>
#include <string>
#include <vector>

namespace clang {

class DiagnosticCheckpoint {
public:
  /// Opens a checkpoint: from now on the diagnostics reported to \p Diags
  /// are held.
  explicit DiagnosticCheckpoint(DiagnosticsEngine &Diags);
  /// Releases what is still held.
  ~DiagnosticCheckpoint();

  DiagnosticCheckpoint(const DiagnosticCheckpoint &) = delete;
  DiagnosticCheckpoint &operator=(const DiagnosticCheckpoint &) = delete;

  /// The diagnostics held so far, in the order they were reported (formatted
  /// when reported).
  ArrayRef<StoredDiagnostic> held() const;

  /// Whether an error or a fatal error is held.
  bool hasError() const;

  /// The messages of the held errors, one per line, without locations (the
  /// failure message of a native call).
  std::string errorText() const;

  /// Emits the held diagnostics to the consumer (to the enclosing
  /// checkpoint's, if any) in order, and closes the checkpoint. They are
  /// counted once, when they were reported.
  void release();

  /// Withdraws the held diagnostics and closes the checkpoint: the
  /// engine's error state is restored to what it was when the checkpoint
  /// was opened.
  void drop();

  bool isOpen() const { return Open; }

private:
  /// The consumer while the checkpoint is open: keeps each diagnostic. A
  /// member, so that an empty checkpoint (one per evaluation frame of the
  /// effect journal) allocates nothing; the checkpoint cannot move while the
  /// engine points at it.
  class Buffer final : public DiagnosticConsumer {
  public:
    std::vector<StoredDiagnostic> Diags;
    void HandleDiagnostic(DiagnosticsEngine::Level Level,
                          const Diagnostic &Info) override;
  };

  /// Gives the consumer back to the engine.
  void close();

  DiagnosticsEngine &Diags;
  Buffer Buf;
  DiagnosticConsumer *Prev;
  std::unique_ptr<DiagnosticConsumer> PrevOwner;
  DiagnosticsEngine::ErrorState Saved;
  bool Open = true;
};

} // namespace clang

#endif // LLVM_CLANG_SEMA_DIAGNOSTICCHECKPOINT_H
