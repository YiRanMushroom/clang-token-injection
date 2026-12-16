//===--- TextOrigin.h - Buffers of tokenize text with an origin -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The text of std::meta::tokenize given a std::meta::text_origin
// (recon/spec/behavior.md 1.3) is lexed in a buffer of its own, included at
// the tokenize call, whose line note names the origin: diagnostics on its
// tokens are reported at the origin, with one note at the call
// (DiagnosticsEngine::ProcessDiag).
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_BASIC_TEXTORIGIN_H
#define LLVM_CLANG_BASIC_TEXTORIGIN_H

#include "clang/Basic/SourceManager.h"
#include "llvm/ADT/StringRef.h"

namespace clang {

/// The name of a buffer of tokenize text with an origin.
inline constexpr llvm::StringLiteral TextOriginBufferName = "<text_origin>";

/// Whether \p FID is a buffer of tokenize text with an origin.
inline bool isTextOriginBuffer(const SourceManager &SM, FileID FID) {
  if (FID.isInvalid() || SM.getFileEntryRefForID(FID))
    return false;
  bool Invalid = false;
  const SrcMgr::SLocEntry &E = SM.getSLocEntry(FID, &Invalid);
  if (Invalid || !E.isFile())
    return false;
  std::optional<llvm::MemoryBufferRef> B =
      E.getFile().getContentCache().getBufferIfLoaded();
  return B && B->getBufferIdentifier() == TextOriginBufferName;
}

} // namespace clang

#endif
