//===--- DiagnosticCheckpoint.cpp - Diagnostics since a checkpoint --------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements diagnostics since a checkpoint (token injection).
//
//===----------------------------------------------------------------------===//

#include "clang/Sema/DiagnosticCheckpoint.h"

using namespace clang;

/// The consumer while a checkpoint is open: keeps each diagnostic.
class DiagnosticCheckpoint::Buffer final : public DiagnosticConsumer {
public:
  std::vector<StoredDiagnostic> Diags;

  void HandleDiagnostic(DiagnosticsEngine::Level Level,
                        const Diagnostic &Info) override {
    DiagnosticConsumer::HandleDiagnostic(Level, Info);
    Diags.emplace_back(Level, Info);
  }
};

DiagnosticCheckpoint::DiagnosticCheckpoint(DiagnosticsEngine &Diags)
    : Diags(Diags), Buf(std::make_unique<Buffer>()), Prev(Diags.getClient()),
      PrevOwner(Diags.takeClient()), Saved(Diags.getErrorState()) {
  Diags.setClient(Buf.get(), /*ShouldOwnClient=*/false);
}

DiagnosticCheckpoint::~DiagnosticCheckpoint() {
  if (Open)
    release();
}

ArrayRef<StoredDiagnostic> DiagnosticCheckpoint::held() const {
  return Buf->Diags;
}

bool DiagnosticCheckpoint::hasError() const {
  for (const StoredDiagnostic &D : Buf->Diags)
    if (D.getLevel() >= DiagnosticsEngine::Error)
      return true;
  return false;
}

std::string DiagnosticCheckpoint::errorText() const {
  std::string Text;
  for (const StoredDiagnostic &D : Buf->Diags) {
    if (D.getLevel() < DiagnosticsEngine::Error)
      continue;
    if (!Text.empty())
      Text += '\n';
    Text += D.getMessage();
  }
  return Text;
}

void DiagnosticCheckpoint::close() {
  assert(Open && "checkpoint closed twice");
  assert(Diags.getClient() == Buf.get() &&
         "checkpoints closed out of order, or the consumer was replaced");
  if (PrevOwner)
    Diags.setClient(PrevOwner.release(), /*ShouldOwnClient=*/true);
  else
    Diags.setClient(Prev, /*ShouldOwnClient=*/false);
  Open = false;
}

void DiagnosticCheckpoint::release() {
  close();
  // Report(StoredDiagnostic) counts warnings again; they were counted when
  // they were reported (errors are counted only then).
  unsigned NumWarnings = Diags.getNumWarnings();
  for (const StoredDiagnostic &D : Buf->Diags)
    Diags.Report(D);
  Diags.setNumWarnings(NumWarnings);
  Buf->Diags.clear();
}

void DiagnosticCheckpoint::drop() {
  close();
  Diags.setErrorState(Saved);
  Buf->Diags.clear();
}
