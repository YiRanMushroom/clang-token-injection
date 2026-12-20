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
// origin with one note at the tokenize call;
// any other diagnostic in injected code is followed by a note per level of
// its injection.
//
//===----------------------------------------------------------------------===//

#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Basic/CharInfo.h"
#include "clang/Basic/Diagnostic.h"
#include "clang/Basic/DiagnosticOptions.h"
#include "clang/Basic/FileManager.h"
#include "clang/Basic/OperatorKinds.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Basic/TextOrigin.h"

using namespace clang;

/// The name of the macro whose call starts at \p Text: the identifier of
/// name!(...), or, for the call of an operator macro, which starts at its
/// operator, 'operator' and that operator (the longest one \p Text starts
/// with; a bracket stands for the pair). \p IsOperator tells which.
static std::string macroCallName(StringRef Text, bool &IsOperator) {
  size_t Length = 0;
  while (Length < Text.size() &&
         (isAsciiIdentifierContinue(Text[Length]) || !isASCII(Text[Length])))
    ++Length;
  IsOperator = Length == 0;
  if (!IsOperator)
    return Text.take_front(Length).str();
  if (Text.starts_with("[") || Text.starts_with("("))
    return ("operator" + Text.take_front(1) + (Text[0] == '[' ? "]" : ")"))
        .str();
  StringRef Op;
  for (unsigned K = OO_None + 1; K != NUM_OVERLOADED_OPERATORS; ++K) {
    StringRef Spelling =
        getOperatorSpelling(static_cast<OverloadedOperatorKind>(K));
    if (Spelling.size() > Op.size() && Text.starts_with(Spelling))
      Op = Spelling;
  }
  return ("operator" + Op).str();
}

/// Reports the note of the level \p L of an expansion chain that an
/// injection made, at the site of that level.
static void reportTokenInjectionExpansion(DiagnosticsEngine &Diags,
                                          SourceLocation L) {
  const SourceManager &SM = Diags.getSourceManager();
  const SrcMgr::ExpansionInfo &Expansion =
      SM.getSLocEntry(SM.getFileID(L)).getExpansion();
  SourceLocation Site = Expansion.getExpansionLocStart();
  // A macro call: the site starts at the macro name, or at the operator.
  std::string Name;
  bool IsOperator = false;
  if (Expansion.getKind() == SrcMgr::ExpansionKind::MacroCall) {
    bool Invalid = false;
    StringRef Text =
        SM.getBufferData(SM.getFileID(SM.getSpellingLoc(Site)), &Invalid);
    if (!Invalid)
      Name = macroCallName(
          Text.drop_front(SM.getFileOffset(SM.getSpellingLoc(Site))),
          IsOperator);
  }
  Diags.Report(Site, diag::note_ti_expansion)
      << unsigned(Expansion.getKind()) - 1 << Name << IsOperator;
}

/// Token injection: reports, after a diagnostic at \p Loc, a note for each
/// level of the expansion chain of \p Loc that an injection made (the kinds
/// of SrcMgr::ExpansionKind other than Macro), at the site of that level,
/// from the innermost level outward. They are diagnostics of their own, so
/// that -verify sees them, and reported here, so that they follow every
/// diagnostic, the parser's and Sema's alike. A chain longer than
/// -fmacro-backtrace-limit shows its innermost and outermost levels, as a
/// macro backtrace does.
static void reportTokenInjectionExpansions(DiagnosticsEngine &Diags,
                                           SourceLocation Loc) {
  if (!Loc.isMacroID() || !Diags.hasSourceManager())
    return;
  const SourceManager &SM = Diags.getSourceManager();
  SmallVector<SourceLocation, 8> Levels;
  for (SourceLocation L = Loc; L.isMacroID();
       L = SM.getImmediateMacroCallerLoc(L))
    if (!SM.isMacroArgExpansion(L) && SM.getSLocEntry(SM.getFileID(L))
                                          .getExpansion()
                                          .isTokenInjectionExpansion())
      Levels.push_back(L);
  unsigned Limit = Diags.getDiagnosticOptions().MacroBacktraceLimit;
  if (Limit == 0 || Levels.size() <= Limit) {
    for (SourceLocation L : Levels)
      reportTokenInjectionExpansion(Diags, L);
    return;
  }
  unsigned Inner = Limit / 2, Outer = Limit - Inner;
  for (SourceLocation L : ArrayRef(Levels).take_front(Inner))
    reportTokenInjectionExpansion(Diags, L);
  // At the call in the file that the whole chain expands.
  Diags.Report(SM.getExpansionLoc(Loc), diag::note_ti_expansions_skipped)
      << unsigned(Levels.size() - Limit);
  for (SourceLocation L : ArrayRef(Levels).take_back(Outer))
    reportTokenInjectionExpansion(Diags, L);
}

/// Where a diagnostic at \p Loc, spelled in a text origin buffer, goes: the
/// position in the origin, in the file itself if it can be opened, else in
/// the buffer, which presumes that position.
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
  // The tokenize call: once for a diagnostic and its notes.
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
      DiagID != diag::note_ti_expansions_skipped &&
      DiagID != diag::note_ti_text_origin)
    reportTokenInjectionExpansions(*this, Loc);
}
