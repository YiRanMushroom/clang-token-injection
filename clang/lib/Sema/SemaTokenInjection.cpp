//===--- SemaTokenInjection.cpp - Semantic analysis for token injection ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the Sema part of the token injection extension.
//
//===----------------------------------------------------------------------===//

#include "clang/Sema/SemaTokenInjection.h"
#include "clang/AST/TokenInjectionDump.h"
#include "clang/Sema/SemaDecorator.h"
#include "clang/Sema/SemaNative.h"
#include "clang/AST/TokenRecorder.h"
#include "clang/Lex/Preprocessor.h"
#include "SemaMetaImpl.h"
#include "clang/AST/DeclCXX.h"
#include "clang/Basic/Builtins.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Sema/DeclSpec.h"
#include "clang/Sema/Lookup.h"
#include "PreprocessorMacros.h"
#include "clang/Sema/EffectJournal.h"
#include "clang/Sema/Sema.h"

using namespace clang;

SemaTokenInjection::SemaTokenInjection(Sema &S) : SemaBase(S) {
  // Token injection records every token the parser receives the first time
  // (clang/AST/TokenRecorder.h): for token reflections, for the receivers of
  // macro calls, which are the tokens as written (ParseMacroCall.cpp), and
  // for source_text_of of tokens that went through the preprocessor.
  if (S.getLangOpts().TokenInjection) {
    Recorder = std::make_shared<TokenRecorder>();
    S.getPreprocessor().addTokenWatcher(
        [R = Recorder](const Token &Tok) { R->record(Tok); });
  }
  // The dumps (clang/AST/TokenInjectionDump.h).
  const LangOptions &LO = S.getLangOpts();
  if (LO.TokenInjection && !LO.TokenInjectionDumpFile.empty())
    InjectionDump = TokenInjectionDump::create(
        S.getASTContext(), LO.TokenInjectionDumpFile, "injection");
  if (LO.TokenInjection && !LO.TokenInjectionClassDumpFile.empty())
    ClassFinalDump = TokenInjectionDump::create(
        S.getASTContext(), LO.TokenInjectionClassDumpFile, "class-final");
}

SemaTokenInjection::~SemaTokenInjection() = default;

void SemaTokenInjection::recordForGeneratedView() {
  if (!ClassFinalDump)
    ClassFinalDump = TokenInjectionDump::createRecorder(getASTContext());
}

Module *SemaTokenInjection::instantiationModule(const Decl *D) const {
  for (; D; D = D->getDeclContext() ? Decl::castFromDeclContext(D->getDeclContext())
                                    : nullptr) {
    const Decl *Pattern = nullptr;
    if (const auto *RD = dyn_cast<CXXRecordDecl>(D))
      Pattern = RD->getTemplateInstantiationPattern();
    else if (const auto *FD = dyn_cast<FunctionDecl>(D))
      Pattern = FD->getTemplateInstantiationPattern();
    else if (const auto *VD = dyn_cast<VarDecl>(D))
      Pattern = VD->getTemplateInstantiationPattern();
    if (!Pattern)
      continue;
    Module *M = Pattern->getOwningModuleForLinkage();
    if (!M || M == SemaRef.getCurrentModule())
      return nullptr;
    return M;
  }
  return nullptr;
}

SemaDecorator &SemaTokenInjection::decorators() {
  if (!Decorators)
    Decorators = std::make_unique<SemaDecorator>(SemaRef);
  return *Decorators;
}

SemaNative &SemaTokenInjection::native() {
  if (!Native)
    Native = std::make_unique<SemaNative>(SemaRef);
  return *Native;
}

void SemaTokenInjection::nativeLibraryDecls(
    SmallVectorImpl<const NamedDecl *> &Decls) {
  if (Native)
    Native->libraryDecls(Decls);
}


void SemaTokenInjection::diagnoseNativeCallsNotRun() {
  if (Native)
    Native->diagnoseNotRun();
}

void SemaTokenInjection::releaseNativeCode() {
  if (Native)
    Native->release();
}

bool SemaTokenInjection::usedNativeCode() const {
  return Native && Native->usedNativeCode();
}

sema::EffectJournal &SemaTokenInjection::getEffectJournal() {
  if (!Journal)
    Journal = std::make_unique<sema::EffectJournal>(SemaRef);
  return *Journal;
}

namespace clang {
// __builtin_ti_test_generic0 (TokenInjectionNodeTest.cpp).
ExprResult checkTokenInjectionNodeTestHook(Sema &S, CallExpr *Call);
} // namespace clang

ExprResult SemaTokenInjection::CheckBuiltinFunctionCall(unsigned BuiltinID,
                                                        CallExpr *TheCall) {
  // Native compile-time code: replaced (SemaNative.cpp).
  if (BuiltinID == Builtin::BI__builtin_ti_native_ref)
    return native().checkRef(TheCall);
  // The metafunction builtins (SemaMetaTokens.cpp).
  bool Handled = false;
  if (checkMetaTokenInjectionCall(SemaRef, BuiltinID, TheCall, Handled))
    return ExprError();
  if (Handled)
    return TheCall;
  switch (BuiltinID) {
  case Builtin::BI__builtin_ti_test_parse_stmts:
  case Builtin::BI__builtin_ti_test_parse_members:
  case Builtin::BI__builtin_ti_test_parse_decls:
  case Builtin::BI__builtin_ti_test_parse_expr:
  case Builtin::BI__builtin_ti_test_generic1:
  case Builtin::BI__builtin_ti_test_generic4:
    return CheckParseTestBuiltinCall(BuiltinID, TheCall);
  case Builtin::BI__builtin_ti_test_generic0:
  case Builtin::BI__builtin_ti_test_generic2:
    return checkTokenInjectionNodeTestHook(SemaRef, TheCall);
  case Builtin::BI__builtin_ti_test_generic3:
    return CheckClassMutationTestBuiltinCall(TheCall);
  default:
    return TheCall;
  }
}

//===----------------------------------------------------------------------===//
// The hiding marker
//===----------------------------------------------------------------------===//

void SemaTokenInjection::checkHidingMarkers(Declarator &D) {
  if (!D.hasAnyHidingMarker())
    return;
  // Only a variable (or structured binding) of a block scope of a function
  // body may be marked: no parameter, member, handler parameter, template
  // parameter, namespace-scope or extern variable, function or typedef.
  bool Allowed = false;
  switch (D.getContext()) {
  case DeclaratorContext::Block:
  case DeclaratorContext::ForInit:
  case DeclaratorContext::SelectionInit:
  case DeclaratorContext::Condition: {
    DeclSpec::SCS SC = D.getDeclSpec().getStorageClassSpec();
    Allowed = SC != DeclSpec::SCS_typedef && SC != DeclSpec::SCS_extern &&
              !D.isFunctionDeclarator();
    break;
  }
  default:
    break;
  }
  if (Allowed)
    return;
  if (D.hasHidingMarker())
    Diag(D.getHidingLoc(), diag::err_ti_hiding_marker_misplaced);
  if (D.isDecompositionDeclarator())
    for (const DecompositionDeclarator::Binding &B :
         D.getDecompositionDeclarator().bindings())
      if (B.HidingLoc.isValid())
        Diag(B.HidingLoc, diag::err_ti_hiding_marker_misplaced);
  D.dropHidingMarkers();
}

/// Whether \p D is a variable a marked declaration may hide: a variable,
/// parameter or structured binding of a function body (also of the
/// enclosing function seen from a lambda, and the init-captures of a lambda).
static bool isHideableVariable(const NamedDecl *D) {
  if (const auto *VD = dyn_cast<VarDecl>(D))
    return VD->isLocalVarDeclOrParm();
  if (isa<BindingDecl>(D))
    return D->getLexicalDeclContext()->isFunctionOrMethod();
  return false;
}

bool SemaTokenInjection::hidesVisibleVariable(
    const LookupResult &Previous) const {
  return Previous.isSingleResult() &&
         isHideableVariable(Previous.getFoundDecl());
}

void SemaTokenInjection::markHidingDeclaration(NamedDecl *New,
                                               SourceLocation MarkerLoc,
                                               LookupResult &Previous) {
  New->addAttr(TIHidingAttr::CreateImplicit(getASTContext(), MarkerLoc));
  // Another kind of entity of the same name in the same scope (a local
  // function or type) is still a conflict.
  if (!Previous.empty() && llvm::all_of(Previous, [](NamedDecl *D) {
        return isHideableVariable(D->getUnderlyingDecl());
      }))
    Previous.clear();
}

void SemaTokenInjection::deferHidingDeclaration(NamedDecl *New, Scope *S) {
  SemaRef.CurContext->addDecl(New);
  PendingHiding[New] = S;
}

void SemaTokenInjection::finishHidingDeclaration(Decl *D) {
  if (PendingHiding.empty())
    return;
  auto It = PendingHiding.find(dyn_cast_or_null<NamedDecl>(D));
  if (It == PendingHiding.end())
    return;
  NamedDecl *ND = It->first;
  Scope *S = It->second;
  PendingHiding.erase(It);
  SemaRef.PushOnScopeChains(ND, S, /*AddToContext=*/false);
}

bool SemaTokenInjection::deferStaticBlockRunnerInit(VarDecl *Var, Module *M) {
  if (!isStaticBlockRunner(Var->getLocation()))
    return false;
  for (const DeclContext *DC = Var->getDeclContext(); DC; DC = DC->getParent())
    if (const auto *RD = dyn_cast<RecordDecl>(DC); RD && !RD->getDeclName()) {
      DeferredRunnerInits.push_back({Var, M});
      return true;
    }
  return false;
}

void SemaTokenInjection::addDeferredStaticBlockRunnerInits() {
  // As Sema::CheckCompleteVariableDeclaration decides for any variable.
  ASTContext &C = getASTContext();
  for (auto [Var, M] : std::exchange(DeferredRunnerInits, {})) {
    if (!C.DeclMustBeEmitted(Var))
      continue;
    GVALinkage Linkage = C.GetGVALinkageForVariable(Var);
    if (M->isHeaderLikeModule() || !isDiscardableGVALinkage(Linkage) ||
        (Linkage == GVA_Internal && !Var->isInline()))
      C.addModuleInitializer(M, Var);
  }
}

bool SemaTokenInjection::isStaticBlockFunction(const FunctionDecl *FD) const {
  if (!FD || StaticBlocks.empty())
    return false;
  // A lambda stands where its introducer does; the function of a block in a
  // class, where its name does: both at the 'static'.
  SourceLocation Loc = FD->getLocation();
  if (const auto *MD = dyn_cast<CXXMethodDecl>(FD);
      MD && MD->getParent()->isLambda())
    Loc = MD->getParent()->getLocation();
  return StaticBlocks.contains(Loc.getRawEncoding());
}
