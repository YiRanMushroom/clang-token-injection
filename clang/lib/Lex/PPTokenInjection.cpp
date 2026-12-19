//===--- PPTokenInjection.cpp - Source locations of injected tokens -------===//
//
// Copyright 2026 Jump Trading LLC
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file gives tokens injected by token injection (token sequences, macro
// calls name!(...), at_runtime, set_body, set_initializer) expansion
// locations, so that a diagnostic in them points at the injection site with a
// note at their spelling.
//
// relocateInjectedTokens is adapted from brevzin/llvm-project, branch
// compiler-explorer/barry, commit 954c3daea842,
// clang/lib/Parse/ParseReflect.cpp:1403-1462 (Parser::relocateExpansionTokens:
// tokens outside the invocation get an expansion whose range is the
// invocation, a token keeps its offset within the expansion, annotation
// extents). Changed: one expansion per run of consecutive tokens instead of one
// per spelling buffer, tokens that already have an expansion location keep it,
// an expansion kind, and a guard on the source location space.
//
//===----------------------------------------------------------------------===//

#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Lex/Preprocessor.h"
#include "clang/Lex/ScratchBuffer.h"
#include "clang/Lex/Token.h"
#include "llvm/ADT/ScopeExit.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/SmallVector.h"
#include <memory>

using namespace clang;

namespace {
/// Tokens of a run are at most this many characters apart in their spelling
/// buffer; the characters between them (an interpolation, whitespace) are
/// covered by the run's entry. The preprocessor uses 50 for macro arguments.
constexpr unsigned MaxRunGap = 64;

/// A run of relocated tokens and its expansion entry.
struct Run {
  FileID FID;
  unsigned Begin, End;
  SourceLocation Base;
};
} // namespace

SourceLocation Preprocessor::createInsertedExpansionLoc(
    SourceLocation Spelling, SourceLocation Begin, SourceLocation End,
    unsigned Length, bool TokenRange, SrcMgr::ExpansionKind Kind) {
  SourceManager &SM = getSourceManager();
  SourceLocation Loc =
      SM.createExpansionLoc(Spelling, Begin, End, Length, TokenRange,
                            /*LoadedID=*/0, /*LoadedOffset=*/0, Kind);
  if (SM.isLoadedSourceLocation(Begin)) {
    PreprocessorLexer *L = getCurrentFileLexer();
    SM.setInsertionPoint(Loc, L ? L->getSourceLocation()
                                : SM.getLocForEndOfFile(SM.getMainFileID()));
  }
  return Loc;
}

/// The file range of an injection site. A point (the site of an injection,
/// or of template code read where it stands) holds no token, also not one
/// that starts there.
namespace {
struct SiteRange {
  FileIDAndOffset Begin, End;
  bool contains(FileID FID, unsigned Off) const {
    return Begin != End && FID == Begin.first && FID == End.first &&
           Off >= Begin.second && Off <= End.second;
  }
};
} // namespace

/// The end offset of the extent of \p Tok, at \p Off in the buffer \p FID; an
/// annotation (which has no length) spans to its end location when that is
/// in the same buffer.
static unsigned tokenExtentEnd(const SourceManager &SM, const Token &Tok,
                               FileID FID, unsigned Off) {
  if (!Tok.isAnnotation())
    return Off + std::max(Tok.getLength(), 1u);
  SourceLocation AnnotEnd = Tok.getAnnotationEndLoc();
  if (AnnotEnd.isFileID()) {
    auto [EndFID, AnnotEndOff] = SM.getDecomposedLoc(AnnotEnd);
    if (EndFID == FID && AnnotEndOff >= Off)
      return AnnotEndOff + 1;
  }
  return Off + 1;
}

/// The run of \p Runs the extent [\p Off, \p EndOff) of \p FID goes into:
/// the last one if it is close enough or covers it, else a new one.
static unsigned addToRuns(SmallVectorImpl<Run> &Runs, FileID FID, unsigned Off,
                          unsigned EndOff) {
  Run *R = Runs.empty() ? nullptr : &Runs.back();
  if (R && R->FID == FID && Off >= R->End && Off - R->End <= MaxRunGap) {
    R->End = std::max(R->End, EndOff);
  } else if (R && R->FID == FID && Off >= R->Begin && EndOff <= R->End) {
    // Inside the current run (an annotation's inner token).
  } else {
    Runs.push_back({FID, Off, EndOff, SourceLocation()});
  }
  return Runs.size() - 1;
}

/// Gives each relocated token of \p Toks (\p RunOf not negative) the location
/// \p Loc.
static void moveRelocatedTo(MutableArrayRef<Token> Toks, ArrayRef<int> RunOf,
                            SourceLocation Loc) {
  for (unsigned I = 0, N = Toks.size(); I != N; ++I) {
    if (RunOf[I] < 0)
      continue;
    if (Toks[I].isAnnotation())
      Toks[I].setAnnotationEndLoc(Loc);
    Toks[I].setLocation(Loc);
  }
}

/// Gives each relocated token of \p Toks its location in the expansion of
/// its run, at its offset in the run.
static void placeInRuns(MutableArrayRef<Token> Toks, ArrayRef<int> RunOf,
                        ArrayRef<Run> Runs,
                        ArrayRef<std::pair<unsigned, unsigned>> Extents) {
  for (unsigned I = 0, N = Toks.size(); I != N; ++I) {
    if (RunOf[I] < 0)
      continue;
    const Run &R = Runs[RunOf[I]];
    auto [Off, EndOff] = Extents[I];
    if (Toks[I].isAnnotation())
      Toks[I].setAnnotationEndLoc(
          R.Base.getLocWithOffset(EndOff - 1 - R.Begin));
    Toks[I].setLocation(R.Base.getLocWithOffset(Off - R.Begin));
  }
}

void Preprocessor::relocateInjectedTokens(MutableArrayRef<Token> Toks,
                                          SourceRange Site,
                                          SrcMgr::ExpansionKind Kind) {
  SourceManager &SM = getSourceManager();
  SourceLocation Begin = Site.getBegin();
  SourceLocation End = Site.getEnd().isValid() ? Site.getEnd() : Begin;
  if (Begin.isInvalid() || Toks.empty())
    return;
  // For editors: the tokens as relocated.
  llvm::scope_exit Record([&] {
    if (RecordTokenSequences)
      InjectedSequences.push_back({Site, Kind, {Toks.begin(), Toks.end()}});
  });
  // Tokens written inside the site (the arguments of a macro call) stay where
  // they are, as Revzin's invocation check does. Not those of a body or an
  // initializer given by set_body or set_initializer: their site is the
  // declaration they go to.
  bool GivenCode = Kind == SrcMgr::ExpansionKind::SetBody ||
                   Kind == SrcMgr::ExpansionKind::SetInitializer;
  SiteRange InSite{SM.getDecomposedLoc(SM.getFileLoc(Begin)),
                   SM.getDecomposedLoc(SM.getFileLoc(End))};

  // A relocated token's run, or -1 for a token that keeps its location.
  SmallVector<int, 64> RunOf(Toks.size(), -1);
  SmallVector<Run, 4> Runs;
  SmallVector<std::pair<unsigned, unsigned>, 64> Extents(Toks.size());
  for (unsigned I = 0, N = Toks.size(); I != N; ++I) {
    Token &Tok = Toks[I];
    SourceLocation Loc = Tok.getLocation();
    if (Loc.isInvalid())
      continue;
    if (Loc.isMacroID()) {
      // A token of a preprocessor macro expanded in the token sequence,
      // outside the site, is an inserted token too: it gets a location at the
      // site, spelled where it is. One re-injected from an earlier expansion
      // keeps its location.
      const SrcMgr::ExpansionInfo &E =
          SM.getSLocEntry(SM.getFileID(Loc)).getExpansion();
      if (E.getKind() != SrcMgr::ExpansionKind::Macro || GivenCode ||
          Tok.isAnnotation())
        continue;
      auto [EFID, EOff] = SM.getDecomposedLoc(SM.getExpansionLoc(Loc));
      if (InSite.contains(EFID, EOff))
        continue;
      Tok.setLocation(createInsertedExpansionLoc(
          SM.getSpellingLoc(Loc), Begin, End, std::max(Tok.getLength(), 1u),
          /*TokenRange=*/true, Kind));
      continue;
    }
    auto [FID, Off] = SM.getDecomposedLoc(Loc);
    if (!GivenCode && InSite.contains(FID, Off))
      continue;
    Extents[I] = {Off, tokenExtentEnd(SM, Tok, FID, Off)};
    RunOf[I] = addToRuns(Runs, FID, Off, Extents[I].second);
  }
  if (Runs.empty())
    return;

  // The guard: half the location space stays for ordinary code. Past the
  // limit, relocated tokens take the site's location.
  uint64_t Needed = 0;
  for (const Run &R : Runs)
    Needed += R.End - R.Begin + 1;
  if (InjectionLocationsExhausted ||
      SM.getNextLocalOffset() + Needed > InjectionLocationLimit) {
    if (!InjectionLocationsExhausted) {
      InjectionLocationsExhausted = true;
      Diag(Begin, diag::warn_ti_injection_locations_exhausted);
    }
    moveRelocatedTo(Toks, RunOf, Begin);
    return;
  }
  for (Run &R : Runs)
    R.Base = createInsertedExpansionLoc(SM.getComposedLoc(R.FID, R.Begin),
                                        Begin, End, R.End - R.Begin,
                                        /*TokenRange=*/true, Kind);
  placeInRuns(Toks, RunOf, Runs, Extents);
}

void Preprocessor::recordTokenSequenceInjection(SourceLocation Point,
                                                ArrayRef<Token> Toks) {
  if (!RecordTokenSequences || Point.isInvalid())
    return;
  SourceManager &SM = getSourceManager();
  TokenSequenceInjection Rec;
  Rec.Point = Point;
  for (const Token &Tok : Toks) {
    SourceLocation Loc = Tok.getLocation();
    if (!Loc.isMacroID())
      continue;
    const SrcMgr::SLocEntry &E = SM.getSLocEntry(SM.getFileID(Loc));
    if (!E.isExpansion() ||
        E.getExpansion().getKind() != SrcMgr::ExpansionKind::Injection)
      continue;
    SourceLocation Spelling = SM.getSpellingLoc(Loc);
    if (Rec.Spellings.empty() || Rec.Spellings.back() != Spelling)
      Rec.Spellings.push_back(Spelling);
  }
  if (!Rec.Spellings.empty())
    TokenSequenceInjections.push_back(std::move(Rec));
}

void Preprocessor::EnterInjectedTokenStream(ArrayRef<Token> Toks,
                                            SourceRange Site,
                                            SrcMgr::ExpansionKind Kind) {
  auto Buf = std::make_unique<Token[]>(Toks.size());
  std::copy(Toks.begin(), Toks.end(), Buf.get());
  relocateInjectedTokens(MutableArrayRef<Token>(Buf.get(), Toks.size()), Site,
                         Kind);
  EnterTokenStream(std::move(Buf), Toks.size(),
                   /*DisableMacroExpansion=*/true, /*IsReinject=*/true);
}

void Preprocessor::spellTokensInScratch(MutableArrayRef<Token> Toks,
                                        ArrayRef<StringRef> Spellings) {
  assert(Toks.size() == Spellings.size() && "one spelling per token");
  if (Toks.empty())
    return;
  // One space between spellings, so that a token followed by another is
  // never read as one token (a numeric literal parser looks at the next
  // character).
  SmallString<256> Text;
  SmallVector<unsigned, 32> Offsets;
  for (StringRef S : Spellings) {
    if (!Offsets.empty())
      Text += ' ';
    Offsets.push_back(Text.size());
    Text += S;
  }
  const char *Data = nullptr;
  SourceLocation Start = ScratchBuf->getToken(Text.data(), Text.size(), Data);
  for (unsigned I = 0, N = Toks.size(); I != N; ++I) {
    Token &Tok = Toks[I];
    Tok.setLocation(Start.getLocWithOffset(Offsets[I]));
    Tok.setLength(Spellings[I].size());
    if (Tok.is(tok::raw_identifier))
      Tok.setRawIdentifierData(Data + Offsets[I]);
    else if (Tok.isLiteral())
      Tok.setLiteralData(Data + Offsets[I]);
  }
}

/// The kind of module or import declaration that starts at \p Toks[I]: a
/// module directive keyword of
/// the preprocessor anywhere (tokens lexed at the start of a line, e.g. in the
/// arguments of a macro call), or, at the start of a declaration or statement,
/// an optional 'export', then 'module' followed by ';', ':' or an identifier,
/// or 'import' followed by an identifier, '<', ':', a string literal or a
/// header name. 0: none, 1: module, 2: import. \p At is the token to report.
static unsigned moduleDeclarationAt(ArrayRef<Token> Toks, size_t I,
                                    bool AtStart, size_t &At) {
  size_t K = I;
  if (Toks[K].is(tok::kw_export) && K + 1 < Toks.size())
    ++K;
  At = K;
  if (Toks[K].isOneOf(tok::kw_module, tok::kw_import) && (AtStart || K == I))
    return Toks[K].is(tok::kw_module) ? 1 : 2;
  if (!AtStart || K + 1 >= Toks.size() || Toks[K].isNot(tok::identifier))
    return 0;
  const Token &Next = Toks[K + 1];
  const IdentifierInfo *II = Toks[K].getIdentifierInfo();
  if (II->isStr("module") &&
      Next.isOneOf(tok::semi, tok::colon, tok::identifier))
    return 1;
  if (II->isStr("import") &&
      (Next.isOneOf(tok::identifier, tok::less, tok::colon, tok::header_name) ||
       tok::isStringLiteral(Next.getKind())))
    return 2;
  return 0;
}

bool Preprocessor::dropInjectedModuleDeclarations(
    SmallVectorImpl<Token> &Toks) {
  // Tokens produced by metaprogramming come after preprocessing and after
  // dependency scanning, so they cannot change the module structure of the
  // translation unit.
  bool Any = false;
  unsigned LiteralDepth = 0;
  bool AtStart = true;
  size_t Out = 0;
  for (size_t I = 0, N = Toks.size(); I != N; ++I) {
    Token T = Toks[I];
    if (LiteralDepth) {
      if (T.is(tok::l_brace))
        ++LiteralDepth;
      else if (T.is(tok::r_brace))
        --LiteralDepth;
      AtStart = false;
      Toks[Out++] = T;
      continue;
    }
    if (T.is(tok::l_brace) && I && Toks[I - 1].is(tok::caretcaret)) {
      LiteralDepth = 1;
      Toks[Out++] = T;
      continue;
    }
    size_t At = I;
    unsigned Kind = moduleDeclarationAt(Toks, I, AtStart, At);
    AtStart = T.isOneOf(tok::semi, tok::l_brace, tok::r_brace);
    if (!Kind) {
      Toks[Out++] = T;
      continue;
    }
    Any = true;
    Diag(Toks[At], diag::err_ti_injected_module_decl) << (Kind - 1);
    // Drop the declaration; its semicolon stays as an empty declaration.
    while (I != N && Toks[I].isNot(tok::semi))
      ++I;
    if (I == N)
      break;
    Toks[Out++] = Toks[I];
    AtStart = true;
  }
  Toks.truncate(Out);
  return Any;
}

//===----------------------------------------------------------------------===//
// std::meta::preprocess
//===----------------------------------------------------------------------===//

PreprocessMacroSource::~PreprocessMacroSource() = default;

void Preprocessor::expandWithMacroSource(ArrayRef<Token> Toks,
                                         PreprocessMacroSource &Source,
                                         DiagnosticsEngine &TempDiags,
                                         SmallVectorImpl<Token> &Out) {
  // The tokens go on the lexer stack above whatever is being lexed (the
  // caching layer of tentative parsing is left and entered again), followed
  // by an end of file that stops the expansion: a function-like macro whose
  // call is not closed reads it and reports the error.
  bool WasCaching = InCachingLexMode();
  if (WasCaching)
    ExitCachingLexMode();
  // Nothing of this is a token of the translation unit: no watcher, no
  // callback, no import or module state (the nested level keeps Lex from
  // updating it), no diagnostic of the program.
  auto Watcher = std::move(OnToken);
  OnToken = nullptr;
  std::unique_ptr<PPCallbacks> SavedCallbacks = std::move(Callbacks);
  DiagnosticsEngine *SavedDiags = Diags;
  Diags = &TempDiags;
  PreprocessMacroSource *SavedSource = ActiveMacroSource;
  ActiveMacroSource = &Source;
  Token SavedExport = LastExportKeyword;
  Token SavedVersionWord = LastVersionWord;
  bool SavedDisable = DisableMacroExpansion;
  DisableMacroExpansion = false;
  ++LexLevel;

  size_t Depth = IncludeMacroStack.size();
  auto Buf = std::make_unique<Token[]>(Toks.size() + 1);
  std::copy(Toks.begin(), Toks.end(), Buf.get());
  Token &End = Buf[Toks.size()];
  End.startToken();
  End.setKind(tok::eof);
  End.setLocation(Toks.empty() ? SourceLocation() : Toks.back().getLocation());
  EnterTokenStream(std::move(Buf), Toks.size() + 1,
                   /*DisableMacroExpansion=*/false, /*IsReinject=*/false);
  for (;;) {
    Token Tok;
    Lex(Tok);
    if (Tok.is(tok::eof))
      break;
    Out.push_back(Tok);
  }
  while (IncludeMacroStack.size() > Depth)
    RemoveTopOfLexerStack();

  --LexLevel;
  DisableMacroExpansion = SavedDisable;
  LastExportKeyword = SavedExport;
  LastVersionWord = SavedVersionWord;
  ActiveMacroSource = SavedSource;
  Diags = SavedDiags;
  Callbacks = std::move(SavedCallbacks);
  OnToken = std::move(Watcher);
  if (WasCaching)
    EnterCachingLexModeUnchecked();
}

/// A diagnostic pragma takes effect from its location on (the diagnostic
/// state is kept by position in each file and expansion). Relocated tokens
/// spelled in several buffers are in several expansions, all at the same
/// position of the site, which would not order a pragma with the tokens
/// after it. So the relocated tokens of \p Toks (those of the first site)
/// are spelled again, in order, in one scratch buffer and relocated once
/// more: one expansion, in which each token comes after the ones before it.
static void respellInOneExpansion(Preprocessor &PP,
                                  MutableArrayRef<Token> Toks) {
  SourceManager &SM = PP.getSourceManager();
  std::optional<SourceRange> Site;
  SrcMgr::ExpansionKind Kind = SrcMgr::ExpansionKind::Macro;
  SmallVector<Token, 32> Respell;
  SmallVector<std::string, 32> Spellings;
  SmallVector<unsigned, 32> Index;
  for (unsigned I = 0, N = Toks.size(); I != N; ++I) {
    SourceLocation L = Toks[I].getLocation();
    if (Toks[I].isAnnotation() || !L.isMacroID())
      continue;
    const SrcMgr::ExpansionInfo &E =
        SM.getSLocEntry(SM.getFileID(L)).getExpansion();
    if (!E.isTokenInjectionExpansion())
      continue;
    SourceRange R(E.getExpansionLocStart(), E.getExpansionLocEnd());
    if (!Site) {
      Site = R;
      Kind = E.getKind();
    } else if (*Site != R) {
      continue;
    }
    Index.push_back(I);
    Respell.push_back(Toks[I]);
    Spellings.push_back(PP.getSpelling(Toks[I]));
  }
  if (!Site || Respell.empty())
    return;
  SmallVector<StringRef, 32> Refs(Spellings.begin(), Spellings.end());
  PP.spellTokensInScratch(Respell, Refs);
  PP.relocateInjectedTokens(Respell, *Site, Kind);
  for (unsigned K = 0, N = Index.size(); K != N; ++K)
    Toks[Index[K]] = Respell[K];
}

bool Preprocessor::runInjectedPragmas(SmallVectorImpl<Token> &Toks) {
  auto IsPragma = [&](const Token &T) {
    return !T.isAnnotation() && isPragmaOperator(T.getIdentifierInfo());
  };
  if (llvm::none_of(Toks, IsPragma))
    return false;
  respellInOneExpansion(*this, Toks);
  // The operator is handled as the preprocessor handles it in a source file:
  // the tokens after it go on the lexer stack (the caching layer of tentative
  // parsing is left and entered again), followed by an end of file that
  // marks their end; the handler reads its parenthesized operand from them
  // and leaves in its token what follows the pragma. The other tokens are
  // not looked at (macro expansion is disabled for the stream).
  bool WasCaching = InCachingLexMode();
  if (WasCaching)
    ExitCachingLexMode();
  Token SavedExport = LastExportKeyword;
  Token SavedVersionWord = LastVersionWord;
  ++LexLevel;
  size_t Depth = IncludeMacroStack.size();

  SmallVector<Token, 32> Out;
  size_t I = 0, N = Toks.size();
  while (I != N && !IsPragma(Toks[I]))
    Out.push_back(Toks[I++]);
  if (I != N) {
    auto Buf = std::make_unique<Token[]>(N - I);
    std::copy(Toks.begin() + I + 1, Toks.end(), Buf.get());
    Token &End = Buf[N - I - 1];
    End.startToken();
    End.setKind(tok::eof);
    End.setLocation(Toks.back().getEndLoc());
    End.setEofData(this);
    EnterTokenStream(std::move(Buf), N - I, /*DisableMacroExpansion=*/true,
                     /*IsReinject=*/true);
    Token Tok = Toks[I];
    for (;;) {
      if (IsPragma(Tok)) {
        bool Saved = InInjectedPragma;
        InInjectedPragma = true;
        // Leaves in Tok the first token after the pragma.
        if (Tok.getIdentifierInfo() == Ident_Pragma)
          Handle_Pragma(Tok);
        else
          HandleMicrosoft__pragma(Tok);
        InInjectedPragma = Saved;
        continue;
      }
      if (Tok.is(tok::eof) && Tok.getEofData() == this)
        break;
      Out.push_back(Tok);
      Lex(Tok);
    }
  }
  while (IncludeMacroStack.size() > Depth)
    RemoveTopOfLexerStack();
  --LexLevel;
  LastExportKeyword = SavedExport;
  LastVersionWord = SavedVersionWord;
  if (WasCaching)
    EnterCachingLexModeUnchecked();
  Toks.assign(Out.begin(), Out.end());
  return true;
}
