//===--- DiagnosticTokenInjection.cpp - Token injection notes -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The part of DiagnosticsEngine::ProcessDiag that token injection adds: a
// diagnostic on tokens of tokenize with a text_origin is reported at the
// origin with one note at the tokenize call (recon/spec/behavior.md 1.3);
// any other diagnostic in injected code is followed by a note per level of
// its injection.
//
//===----------------------------------------------------------------------===//

#include "clang/Basic/CharInfo.h"
#include "clang/Basic/Diagnostic.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Basic/FileManager.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Basic/TextOrigin.h"

using namespace clang;

/// Token injection: reports, after a diagnostic at \p Loc, a note for each
/// level of the expansion chain of \p Loc that an injection made (the kinds
/// of SrcMgr::ExpansionKind other than Macro), at the site of that level,
/// from the innermost level outward. They are diagnostics of their own, so
/// that -verify sees them, and reported here, so that they follow every
/// diagnostic, the parser's and Sema's alike.
static void reportTokenInjectionExpansions(DiagnosticsEngine &Diags,
                                           SourceLocation Loc) {
  if (!Loc.isMacroID() || !Diags.hasSourceManager())
    return;
  const SourceManager &SM = Diags.getSourceManager();
  for (SourceLocation L = Loc; L.isMacroID();
       L = SM.getImmediateMacroCallerLoc(L)) {
    if (SM.isMacroArgExpansion(L))
      continue;
    const SrcMgr::ExpansionInfo &Expansion =
        SM.getSLocEntry(SM.getFileID(L)).getExpansion();
    if (!Expansion.isTokenInjectionExpansion())
      continue;
    SourceLocation Site = Expansion.getExpansionLocStart();
    // A macro call name!(...): the site starts at the macro name.
    StringRef Name;
    if (Expansion.getKind() == SrcMgr::ExpansionKind::MacroCall) {
      bool Invalid = false;
      const char *Begin = SM.getCharacterData(SM.getSpellingLoc(Site), &Invalid);
      const char *End = Begin;
      while (!Invalid && (isAsciiIdentifierContinue(*End) || !isASCII(*End)))
        ++End;
      Name = StringRef(Begin, End - Begin);
    }
    Diags.Report(Site, diag::note_ti_expansion)
        << unsigned(Expansion.getKind()) - 1 << Name << Name.empty();
  }
}

/// Where a diagnostic at \p Loc, spelled in a text origin buffer, goes: the
/// position in the origin, in the file itself if it can be opened, else in
/// the buffer, which presumes that position (spec 1.3).
static SourceLocation textOriginLoc(SourceManager &SM, SourceLocation Loc) {
  PresumedLoc P = SM.getPresumedLoc(Loc);
  if (P.isInvalid())
    return Loc;
  OptionalFileEntryRef F = SM.getFileManager().getOptionalFileRef(
      P.getFilename(), /*OpenFile=*/true);
  if (!F)
    return Loc;
  SourceLocation In = SM.translateLineCol(SM.getOrCreateFileID(*F, SrcMgr::C_User),
                                          P.getLine(), P.getColumn());
  return In.isValid() ? In : Loc;
}

SourceLocation
DiagnosticsEngine::moveToTextOrigin(const DiagnosticBuilder &DiagBuilder) {
  if (!hasSourceManager() || DiagBuilder.DiagLoc.isInvalid())
    return SourceLocation();
  SourceManager &SM = getSourceManager();
  SourceLocation Spelling = SM.getSpellingLoc(DiagBuilder.DiagLoc);
  FileID FID = SM.getFileID(Spelling);
  if (!isTextOriginBuffer(SM, FID))
    return SourceLocation();
  // The builder is done with: this is its last use.
  const_cast<DiagnosticBuilder &>(DiagBuilder).DiagLoc =
      textOriginLoc(SM, Spelling);
  return SM.getIncludeLoc(FID);
}

void DiagnosticsEngine::reportTokenInjectionNotes(Level DiagLevel,
                                                  unsigned DiagID,
                                                  SourceLocation Loc,
                                                  SourceLocation TokenizeCall) {
  // The tokenize call: once for a diagnostic and its notes (spec 1.3).
  if (DiagLevel != Note)
    NotedTokenizeCall = SourceLocation();
  if (TokenizeCall.isValid()) {
    if (TokenizeCall == NotedTokenizeCall)
      return;
    NotedTokenizeCall = TokenizeCall;
    Report(TokenizeCall, diag::note_ti_text_origin);
    return;
  }
  if (DiagID != diag::note_ti_expansion &&
      DiagID != diag::note_ti_text_origin)
    reportTokenInjectionExpansions(*this, Loc);
}
