//===--- SemaMacroCall.cpp - Raw-token macro calls name!(...) -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The Sema part of a raw-token macro call name!(...) (T2-CALL): the lookup of
// the macro, the call name(receiver, args) with two std::meta::token_sequence
// arguments that hold the tokens as written, and its constant evaluation. The
// parser splices the expansion into the token stream (ParseMacroCall.cpp).
//
// The rules are those of the GCC implementation (IMPLEMENTATION_NOTES.md M4
// and the round "! matches macros only"): a macro is whatever ordinary
// overload resolution selects for the two arguments, if it is 'consteval';
// the result converts to token_sequence as by 'return'; no argument-dependent
// lookup; an unqualified name that finds something other than functions (a
// local variable, a data member, a type) ignores it and takes the functions
// of the innermost enclosing namespace that has functions of that name.
//
// A receiver call obj.name!(...) (T2-RECV) looks first at the macros that the
// class of the object (of what it points to, with '->') or one of its bases
// declares as friends under that name; obj.C::name!(...) at those of C, a
// base of that class. Under -fmacro-lookup=lexical the object plays no part.
//
//===----------------------------------------------------------------------===//

#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclFriend.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Expr.h"
#include "clang/AST/TokenInjectionDump.h"
#include "clang/AST/TokenSequence.h"
#include "clang/Basic/DiagnosticSema.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Sema/DeclSpec.h"
#include "clang/Sema/EnterExpressionEvaluationContext.h"
#include "clang/Sema/Initialization.h"
#include "clang/Sema/Lookup.h"
#include "clang/Sema/MandatedEvaluation.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaTokenInjection.h"

using namespace clang;

/// Whether every declaration \p R found is a function or a function template.
static bool foundFunctions(const LookupResult &R) {
  if (R.empty() || R.isAmbiguous())
    return false;
  return llvm::all_of(R, [](NamedDecl *D) {
    D = D->getUnderlyingDecl();
    return isa<FunctionDecl, FunctionTemplateDecl>(D);
  });
}

/// Whether \p D is declared as a raw-token macro:
/// consteval R name(token_sequence, token_sequence, defaulted...), not an
/// implicit object member function. The parameters are compared with the
/// first one, which must be a class named token_sequence.
static bool isRawMacroFunction(const NamedDecl *D) {
  const auto *FD = dyn_cast<FunctionDecl>(D->getUnderlyingDecl());
  if (!FD || !FD->isConsteval() || FD->getNumParams() < 2)
    return false;
  if (const auto *MD = dyn_cast<CXXMethodDecl>(FD);
      MD && MD->isImplicitObjectMemberFunction())
    return false;
  auto Base = [](QualType T) {
    return T.getNonReferenceType().getUnqualifiedType().getCanonicalType();
  };
  QualType TS = Base(FD->getParamDecl(0)->getType());
  const auto *RD = TS->getAsCXXRecordDecl();
  if (!RD || !RD->getIdentifier() ||
      !RD->getIdentifier()->isStr("token_sequence"))
    return false;
  if (Base(FD->getParamDecl(1)->getType()) != TS)
    return false;
  for (unsigned I = 2, N = FD->getNumParams(); I != N; ++I)
    if (!FD->getParamDecl(I)->hasDefaultArg())
      return false;
  return true;
}

/// The lookup of the macro name: ordinary lookup, and for an unqualified name
/// the "macros only" rule. Returns false if nothing usable was found (\p R
/// then holds what the ordinary lookup found, for the diagnostic).
static bool lookupMacro(Sema &S, Scope *Sc, CXXScopeSpec &SS, LookupResult &R) {
  if (!S.LookupParsedName(R, Sc, &SS, /*ObjectType=*/QualType()))
    return false;
  if (SS.isNotEmpty() || R.isAmbiguous())
    return foundFunctions(R);
  if (foundFunctions(R)) {
    // Member functions are ignored unless one is a static raw-token macro.
    NamedDecl *First = (*R.begin())->getUnderlyingDecl();
    if (!First->getDeclContext()->isRecord() ||
        llvm::any_of(R, isRawMacroFunction))
      return true;
  }
  // Not functions: the functions of the innermost enclosing namespace that
  // has functions of that name (macros are declared at namespace scope).
  LookupResult NS(S, R.getLookupNameInfo(), Sema::LookupOrdinaryName);
  NS.suppressDiagnostics();
  for (DeclContext *DC = S.CurContext->getEnclosingNamespaceContext();;
       DC = DC->getParent()->getEnclosingNamespaceContext()) {
    NS.clear();
    if (S.LookupQualifiedName(NS, DC) && foundFunctions(NS)) {
      R.clear();
      for (NamedDecl *D : NS)
        R.addDecl(D);
      R.resolveKind();
      return true;
    }
    if (DC->isTranslationUnit())
      return false;
  }
}

/// The raw-token macros named \p Name that \p RD or one of its bases
/// declares as friends, added to \p R (GCC cp_macro_friend_macros).
static void addFriendMacros(Sema &S, SourceLocation Loc, CXXRecordDecl *RD,
                            DeclarationName Name, LookupResult &R,
                            llvm::SmallPtrSetImpl<const Decl *> &Seen) {
  if (!RD || !S.isCompleteType(Loc, S.Context.getCanonicalTagType(RD)))
    return;
  RD = RD->getDefinition();
  if (!RD || !Seen.insert(RD).second)
    return;
  for (FriendDecl *F : RD->friends()) {
    NamedDecl *D = F->getFriendDecl();
    if (D && D->getDeclName() == Name && isRawMacroFunction(D) &&
        Seen.insert(D->getCanonicalDecl()).second)
      R.addDecl(D);
  }
  for (const CXXBaseSpecifier &B : RD->bases())
    addFriendMacros(S, Loc, B.getType()->getAsCXXRecordDecl(), Name, R, Seen);
}

/// The friend macros of the receiver of a call (see the file comment): true
/// if there are some (\p R then holds them), false if there are none or
/// after an error (\p Failed).
static bool lookupFriendMacros(Sema &S, Scope *Sc, const CXXScopeSpec &SS,
                               const SemaTokenInjection::MacroReceiver &Recv,
                               LookupResult &R, bool &Failed) {
  Failed = false;
  if (!Recv.Object || S.getLangOpts().getMacroLookup() ==
                          LangOptions::MacroLookupKind::Lexical)
    return false;
  CXXRecordDecl *Qual = nullptr;
  if (SS.isNotEmpty()) {
    Qual = dyn_cast_or_null<CXXRecordDecl>(S.computeDeclContext(SS, false));
    // A namespace qualifier names the macro as written.
    if (!Qual)
      return false;
  }
  SourceLocation Loc = R.getNameLoc();
  // The class of the object; with '->', of what it points to, through
  // operator-> (errors there are the expansion's to report).
  QualType ObjTy = Recv.Object->getType().getNonReferenceType();
  if (Recv.IsArrow) {
    Sema::TentativeAnalysisScope Trap(S);
    ParsedType ObjectType;
    bool MayBePseudoDestructor = false;
    ExprResult Base = S.ActOnStartCXXMemberReference(
        Sc, Recv.Object, Loc, tok::arrow, ObjectType, MayBePseudoDestructor);
    if (Base.isInvalid() || !ObjectType)
      return false;
    ObjTy = ObjectType.get();
  }
  CXXRecordDecl *RD = ObjTy->getAsCXXRecordDecl();
  if (!RD)
    return false;
  if (Qual) {
    if (RD->getCanonicalDecl() != Qual->getCanonicalDecl() &&
        !RD->isDerivedFrom(Qual)) {
      S.Diag(Loc, diag::err_qualified_member_of_unrelated) << Qual << ObjTy;
      Failed = true;
      return false;
    }
    RD = Qual;
  }
  LookupResult F(S, R.getLookupNameInfo(), Sema::LookupOrdinaryName);
  F.suppressDiagnostics();
  llvm::SmallPtrSet<const Decl *, 8> Seen;
  addFriendMacros(S, Loc, RD, R.getLookupName(), F, Seen);
  if (F.empty())
    return false;
  R.clear();
  for (NamedDecl *D : F)
    R.addDecl(D);
  R.resolveKind();
  return true;
}

/// The token sequence of a token_sequence value (a class whose first member
/// is a std::meta::info reflecting the sequence).
static const TokenSequence *tokenSequenceOf(const APValue &V) {
  const APValue *R = &V;
  if (R->isStruct() && R->getStructNumFields() != 0)
    R = &R->getStructField(0);
  if (!R->isReflection() || !R->getReflection().isTokenSequence())
    return nullptr;
  return R->getReflection().castAsTokenSequence();
}

const TokenSequence *SemaTokenInjection::ActOnMacroCall(
    Scope *Sc, CXXScopeSpec &SS, IdentifierInfo *Name, SourceLocation NameLoc,
    const MacroReceiver *Receiver, ArrayRef<Token> Args, SourceRange Site) {
  Sema &S = SemaRef;
  // The call is evaluated once, by the first parse that reaches it, and its
  // expansion stays whatever a tentative parse around it decides
  // (ParseMacroCall.cpp). So its errors are reported here, also when the parse
  // that reaches it is a tentative analysis (Sema::TentativeAnalysisScope, the
  // default-argument comma heuristic): a SFINAE trap would swallow them.
  Sema::NonSFINAEContext Reported(S);
  LookupResult R(S, DeclarationNameInfo(Name, NameLoc),
                 Sema::LookupOrdinaryName);
  // Friend macros are named without the qualifier that selected them.
  CXXScopeSpec NoSS;
  CXXScopeSpec *CallSS = &SS;
  bool Failed = false;
  if (Receiver && lookupFriendMacros(S, Sc, SS, *Receiver, R, Failed)) {
    CallSS = &NoSS;
  } else if (Failed) {
    return nullptr;
  } else if (!lookupMacro(S, Sc, SS, R)) {
    if (R.isAmbiguous())
      return nullptr;
    R.suppressDiagnostics();
    if (R.empty())
      Diag(NameLoc, diag::err_undeclared_var_use) << Name;
    else
      Diag(NameLoc, diag::err_ti_macro_not_a_macro) << Name;
    return nullptr;
  }

  // The call is a constant expression of its own wherever it is written
  // (also in a template: the macro sees tokens, never dependent values).
  EnterExpressionEvaluationContext Eval(
      S, Sema::ExpressionEvaluationContext::ConstantEvaluated);
  SourceLocation Loc = Site.getBegin();
  ExprResult Recv = ActOnTokenSequenceLiteral(
      Loc, Site, Receiver ? Receiver->Tokens : ArrayRef<Token>(), {});
  if (Recv.isInvalid())
    return nullptr;
  ExprResult ArgSeq = ActOnTokenSequenceLiteral(Loc, Site, Args, {});
  if (ArgSeq.isInvalid())
    return nullptr;
  QualType SeqTy = Recv.get()->getType();

  NamedDecl *First = (*R.begin())->getUnderlyingDecl();
  ExprResult Fn =
      First->getDeclContext()->isRecord()
          ? S.BuildPossibleImplicitMemberExpr(*CallSS, SourceLocation(), R,
                                              /*TemplateArgs=*/nullptr, Sc)
          : S.BuildDeclarationNameExpr(*CallSS, R, /*NeedsADL=*/false);
  if (Fn.isInvalid())
    return nullptr;
  Expr *CallArgs[] = {Recv.get(), ArgSeq.get()};
  ExprResult Call =
      S.BuildCallExpr(Sc, Fn.get(), NameLoc, CallArgs, Site.getEnd());
  if (Call.isInvalid() || Call.get()->containsErrors())
    return nullptr;
  const FunctionDecl *Macro = nullptr;
  if (const auto *CE = dyn_cast<CallExpr>(Call.get()->IgnoreImplicit())) {
    const FunctionDecl *FD = CE->getDirectCallee();
    Macro = FD;
    if (FD && !FD->isConsteval()) {
      Diag(NameLoc, diag::err_ti_macro_not_consteval) << FD;
      Diag(FD->getLocation(), diag::note_declared_at);
      return nullptr;
    }
  }

  // The result converts to token_sequence as the operand of 'return' would.
  ExprResult Conv = S.PerformCopyInitialization(
      InitializedEntity::InitializeTemporary(SeqTy), NameLoc, Call.get());
  if (!Conv.isInvalid())
    Conv = S.ActOnFinishFullExpr(Conv.get(), NameLoc, /*DiscardedValue=*/false,
                                 /*IsConstexpr=*/true);
  if (Conv.isInvalid())
    return nullptr;

  sema::MandatedEvaluationOptions Opts;
  Opts.Accept = [](const sema::MandatedEvaluation &E) {
    return E.isConstant() && tokenSequenceOf(E.Val);
  };
  // std::meta::macro_receiver_is_arrow() answers for this call while it is
  // evaluated (also in default arguments of the macro).
  MacroCallArrows.push_back(Receiver && Receiver->IsArrow);
  // The expansion log: what the evaluation does is one level deeper than the
  // macro's record, which follows it.
  TokenInjectionDump *Dump = getInjectionDump();
  unsigned DumpLevel = Dump ? Dump->levelOf(NameLoc) : 0;
  if (Dump)
    Dump->pushEvaluation(DumpLevel + 1);
  sema::MandatedEvaluation Result =
      sema::evaluateMandated(S, Conv.get(), ConstantExprKind::Normal, Opts);
  if (Dump)
    Dump->popEvaluation();
  MacroCallArrows.pop_back();
  if (!Result.EffectsKept) {
    if (Result.isConstant()) {
      Diag(NameLoc, diag::err_ti_macro_bad_result) << Name;
    } else if (!Result.alreadyDiagnosed()) {
      Diag(NameLoc, diag::err_ti_macro_not_constant) << Name << Site;
      for (const PartialDiagnosticAt &Note : Result.Notes)
        Diag(Note.first, Note.second);
    }
    return nullptr;
  }
  const TokenSequence *Expansion = tokenSequenceOf(Result.Val);
  if (Dump)
    Dump->record(DumpLevel, Receiver ? "macro:receiver" : "macro:raw",
                 Macro ? Macro->getQualifiedNameAsString()
                       : Name->getName().str(),
                 /*Target=*/"", NameLoc, /*Extra=*/"", Expansion);
  return Expansion;
}
