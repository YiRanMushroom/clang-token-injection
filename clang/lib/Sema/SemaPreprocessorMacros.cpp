//===--- SemaPreprocessorMacros.cpp - Preprocessor macros from code -------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The point of current_preprocessor_context(),
// the macro definitions of a context (from the preprocessor's macro
// directive history at its point, or read from an AST file as text), and
// std::meta::preprocess, which has the preprocessor replace macros in tokens
// with the macros of a context (Preprocessor::expandWithMacroSource).
//
//===----------------------------------------------------------------------===//

#include "PreprocessorMacros.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/TokenSequence.h"
#include "clang/Basic/DiagnosticIDs.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Lex/Lexer.h"
#include "clang/Lex/Preprocessor.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaTokenInjection.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Support/MemoryBuffer.h"

using namespace clang;

using Part = ReflectedPreprocessorPart;

PreprocessorMacros::PreprocessorMacros(Sema &S) : S(S) {
  S.getASTContext().setPreprocessorDefinitionsSource(this);
}

PreprocessorMacros::~PreprocessorMacros() {
  if (S.getASTContext().getPreprocessorDefinitionsSource() == this)
    S.getASTContext().setPreprocessorDefinitionsSource(nullptr);
}

/// "NAME" or "NAME(a, b, ...)" for \p MI.
static std::string macroHead(StringRef Name, const MacroInfo &MI) {
  std::string Out = Name.str();
  if (!MI.isFunctionLike())
    return Out;
  Out += '(';
  ArrayRef<const IdentifierInfo *> Params = MI.params();
  for (unsigned I = 0, N = Params.size(); I != N; ++I) {
    if (I)
      Out += ", ";
    bool Last = I + 1 == N;
    if (Last && MI.isC99Varargs()) {
      Out += "...";
      continue;
    }
    Out += Params[I]->getName();
    if (Last && MI.isGNUVarargs())
      Out += "...";
  }
  Out += ')';
  return Out;
}

namespace {
/// A definition in effect and where it stands in this translation unit: a
/// header unit's where the unit is imported, in the unit's own order there.
struct DefinitionInEffect {
  const IdentifierInfo *II;
  const MacroInfo *MI;
  SourceLocation Place;
};
} // namespace

/// Where the definition \p MD of a macro stands in this translation unit.
static SourceLocation placeOf(Preprocessor &PP, const MacroDefinition &MD) {
  for (const ModuleMacro *MM : MD.getModuleMacros())
    if (MM->getMacroInfo() == MD.getMacroInfo())
      if (SourceLocation Import = PP.getModuleImportLoc(MM->getOwningModule());
          Import.isValid())
        return Import;
  return MD.getMacroInfo()->getDefinitionLoc();
}

void PreprocessorMacros::getDefinitionsAt(
    SourceLocation Point, SmallVectorImpl<Part::Definition> &Out) {
  Preprocessor &PP = S.getPreprocessor();
  ASTContext &C = S.getASTContext();
  SmallVector<DefinitionInEffect, 0> InEffect;
  for (const auto &Entry : PP.macros(/*IncludeExternalMacros=*/true)) {
    const IdentifierInfo *II = Entry.first;
    MacroDefinition MD = PP.getMacroDefinitionAtLoc(II, Point);
    const MacroInfo *MI = MD.getMacroInfo();
    // The macros whose value the implementation computes are not listed.
    if (MI && !MI->isBuiltinMacro())
      InEffect.push_back({II, MI, placeOf(PP, MD)});
  }
  // In the order the definitions stand in the translation unit: the
  // preprocessor's table has none (it is keyed by address).
  SourceManager &SM = S.getSourceManager();
  auto Before = [&SM](SourceLocation A, SourceLocation B) {
    if (A.isValid() != B.isValid())
      return A.isInvalid();
    return A.isValid() && A != B && SM.isBeforeInTranslationUnit(A, B);
  };
  llvm::sort(InEffect, [&](const DefinitionInEffect &A,
                           const DefinitionInEffect &B) {
    if (A.Place != B.Place)
      return Before(A.Place, B.Place);
    SourceLocation LA = A.MI->getDefinitionLoc(), LB = B.MI->getDefinitionLoc();
    if (LA != LB)
      return Before(LA, LB);
    return A.II->getName() < B.II->getName();
  });
  for (const auto &[II, MI, Place] : InEffect) {
    std::string Body;
    for (const Token &T : MI->tokens()) {
      if (!Body.empty())
        Body += ' ';
      Body += PP.getSpelling(T);
    }
    Out.push_back({StringRef(macroHead(II->getName(), *MI)).copy(C),
                   StringRef(Body).copy(C)});
  }
}

MacroInfo *
PreprocessorMacros::buildMacro(const Part::Definition &D, SourceLocation Loc) {
  Preprocessor &PP = S.getPreprocessor();
  SourceManager &SM = S.getSourceManager();
  StringRef Head = D.Name;
  size_t Paren = Head.find('(');
  StringRef Name = Head.substr(0, Paren);

  // The replacement list, lexed in a buffer of its own, included at Loc,
  // or at the start of the main file when Loc is in an AST file (an include
  // location must be one of this translation unit to be written to an AST
  // file of its own).
  SourceLocation IncludeLoc = Loc.isValid() ? SM.getFileLoc(Loc) : Loc;
  if (IncludeLoc.isValid() && SM.isLoadedSourceLocation(IncludeLoc))
    IncludeLoc = SM.getLocForStartOfFile(SM.getMainFileID());
  FileID FID = SM.createFileID(
      llvm::MemoryBuffer::getMemBufferCopy(D.Replacement,
                                           ("<macro " + Name + ">").str()),
      SrcMgr::C_User, 0, 0, IncludeLoc);
  SourceLocation Start = SM.getLocForStartOfFile(FID);
  MacroInfo *MI = PP.AllocateMacroInfo(Start);
  if (Paren != StringRef::npos) {
    MI->setIsFunctionLike();
    StringRef Params = Head.substr(Paren + 1);
    Params.consume_back(")");
    SmallVector<IdentifierInfo *, 4> PIs;
    SmallVector<StringRef, 4> Pieces;
    if (!Params.trim().empty())
      Params.split(Pieces, ',');
    for (unsigned I = 0, N = Pieces.size(); I != N; ++I) {
      StringRef P = Pieces[I].trim();
      if (P == "...") {
        PIs.push_back(PP.getIdentifierInfo("__VA_ARGS__"));
        MI->setIsC99Varargs();
      } else if (P.consume_back("...")) {
        PIs.push_back(PP.getIdentifierInfo(P.trim()));
        MI->setIsGNUVarargs();
      } else {
        PIs.push_back(PP.getIdentifierInfo(P));
      }
    }
    MI->setParameterList(PIs, PP.getPreprocessorAllocator());
  }
  Lexer L(FID, SM.getBufferOrFake(FID), SM, PP.getLangOpts());
  Token T;
  SourceLocation EndLoc = Start;
  SmallVector<Token, 16> Body;
  for (;;) {
    L.LexFromRawLexer(T);
    if (T.is(tok::eof))
      break;
    if (T.is(tok::raw_identifier))
      PP.LookUpIdentifierInfo(T);
    EndLoc = T.getLocation();
    Body.push_back(T);
  }
  MI->setTokens(Body, PP.getPreprocessorAllocator());
  MI->setDefinitionEndLoc(EndLoc);
  return MI;
}

MacroDefinition PreprocessorMacros::lookup(const Part *Defs,
                                           const IdentifierInfo *II,
                                           SourceLocation Loc) {
  Preprocessor &PP = S.getPreprocessor();
  if (Defs->isLive()) {
    MacroDefinition MD = PP.getMacroDefinitionAtLoc(II, Defs->getPoint());
    if (MD.getMacroInfo() && MD.getMacroInfo()->isBuiltinMacro())
      return {};
    return MD;
  }
  std::unique_ptr<ReadMacros> &R = Read[Defs];
  if (!R) {
    R = std::make_unique<ReadMacros>();
    ArrayRef<Part::Definition> All = Defs->getDefinitions(S.getASTContext());
    for (unsigned I = 0, N = All.size(); I != N; ++I)
      R->Index[All[I].Name.substr(0, All[I].Name.find('('))] = I;
  }
  auto Found = R->Built.find(II);
  if (Found != R->Built.end())
    return Found->second;
  MacroDefinition MD;
  auto It = R->Index.find(II->getName());
  if (It != R->Index.end()) {
    MacroInfo *MI = buildMacro(
        Defs->getDefinitions(S.getASTContext())[It->second], Loc);
    auto *DMD = new (PP.getPreprocessorAllocator())
        DefMacroDirective(MI, MI->getDefinitionLoc());
    MD = MacroDefinition(DMD, ModuleMacroInfo());
  }
  R->Built[II] = MD;
  return MD;
}

//===----------------------------------------------------------------------===//
// SemaTokenInjection
//===----------------------------------------------------------------------===//

PreprocessorMacros &SemaTokenInjection::preprocessorMacros() {
  if (!PPMacros)
    PPMacros = std::make_unique<PreprocessorMacros>(SemaRef);
  return *PPMacros;
}

SourceLocation
SemaTokenInjection::getPreprocessorPoint(SourceLocation EvalLoc) {
  // A live context asks the definitions source for its macros.
  (void)preprocessorMacros();
  // In a template, where the construct is written in it, also when it runs
  // at an instantiation; without -fexperimental-macro-support, the point of
  // instantiation (of the outermost instantiation, which is where the
  // program asked for it).
  SourceLocation Loc = EvalLoc;
  if (!getLangOpts().ExperimentalMacroSupport &&
      !SemaRef.CodeSynthesisContexts.empty() &&
      SemaRef.CodeSynthesisContexts.front().PointOfInstantiation.isValid())
    Loc = SemaRef.CodeSynthesisContexts.front().PointOfInstantiation;
  return Loc.isValid() ? SemaRef.getSourceManager().getExpansionLoc(Loc) : Loc;
}

unsigned SemaTokenInjection::getPreprocessorCounter() {
  return SemaRef.getPreprocessor().getCounterValue();
}

namespace {

/// The macros, place and counter of one call of preprocess.
class PreprocessSource final : public PreprocessMacroSource {
public:
  PreprocessSource(Sema &S, PreprocessorMacros &Macros, const Part *Defs,
                   const Part *TU, const Part *Place, SourceLocation Loc)
      : S(S), Macros(Macros), Defs(Defs), TU(TU), Place(Place), Loc(Loc) {}

  MacroDefinition lookupMacro(const IdentifierInfo *II) override {
    return Defs ? Macros.lookup(Defs, II, Loc) : MacroDefinition();
  }
  bool getPlace(std::string &File, unsigned &Line) override {
    if (!Place)
      return false;
    auto [F, L] = Place->getPlace(S.getASTContext());
    File = F.str();
    Line = L;
    return true;
  }
  bool hasCounter() override { return TU != nullptr; }
  unsigned takeCounter() override {
    if (!TU->isLive())
      return TU->takeCounter();
    // The counter of the translation unit being compiled: the source's own.
    Preprocessor &PP = S.getPreprocessor();
    unsigned V = PP.getCounterValue();
    PP.setCounterValue(V + 1);
    return V;
  }
  std::string getAnnotationSpelling(const Token &Tok) override {
    return TokenSequence::printToken(Tok, S.getASTContext());
  }

private:
  Sema &S;
  PreprocessorMacros &Macros;
  const Part *Defs, *TU, *Place;
  SourceLocation Loc;
};

/// Keeps the first error reported during the expansion.
class FirstErrorConsumer final : public DiagnosticConsumer {
public:
  std::string Error;
  void HandleDiagnostic(DiagnosticsEngine::Level Level,
                        const Diagnostic &Info) override {
    DiagnosticConsumer::HandleDiagnostic(Level, Info);
    if (Level < DiagnosticsEngine::Error || !Error.empty())
      return;
    SmallString<128> Msg;
    Info.FormatDiagnostic(Msg);
    Error = Msg.str().str();
  }
};

} // namespace

const TokenSequence *SemaTokenInjection::preprocess(
    const ReflectedPreprocessorPart *Defs, const ReflectedPreprocessorPart *TU,
    const ReflectedPreprocessorPart *Place, const TokenSequence *In,
    SourceLocation Loc, std::string &Error) {
  PreprocessSource Source(SemaRef, preprocessorMacros(), Defs, TU, Place, Loc);
  // An error of the preprocessor (a call that is not closed, a paste that
  // forms no token) is an error of preprocess, not of the program.
  FirstErrorConsumer Errors;
  DiagnosticsEngine &Diags = SemaRef.getDiagnostics();
  DiagnosticsEngine TempDiags(Diags.getDiagnosticIDs(),
                              Diags.getDiagnosticOptions(), &Errors,
                              /*ShouldOwnClient=*/false);
  TempDiags.setSourceManager(&SemaRef.getSourceManager());
  SmallVector<Token, 32> Out;
  SemaRef.getPreprocessor().expandWithMacroSource(In->tokens(), Source,
                                                  TempDiags, Out);
  if (!Errors.Error.empty()) {
    Error = Errors.Error;
    return nullptr;
  }
  // The result is tokens like any others made by code: each is where it is
  // spelled (the tokens given, a macro's replacement, the scratch buffer of
  // a # or ##), not inside an expansion of this call. Injected, they are
  // put at the place of the injection as the tokens of tokenize are
  // (members_of orders the members of a namespace by that place).
  const SourceManager &SM = SemaRef.getSourceManager();
  for (Token &T : Out)
    if (!T.isAnnotation() && T.getLocation().isMacroID())
      T.setLocation(SM.getSpellingLoc(T.getLocation()));
  return TokenSequence::create(SemaRef.getASTContext(), Out);
}
