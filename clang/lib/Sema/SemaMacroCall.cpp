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
// Without a bracket (T2-BRACKETLESS, GCC bracketless-basic.C, seq-var-*.C):
// name! whose name a token sequence variable is (by ordinary lookup) is
// replaced by the variable's value, with or without a bracket after it;
// name! of a raw-token macro is name!(); obj.name! is obj.name!(), and if no
// macro of that name is found, a static token_sequence member name of the
// class of the object replaces name! (the receiver stays).
//
// Expression and operator macros (T2-OPER, GCC 2bedb6d8cf3, IMPLEMENTATION_NOTES
// M8, R6 and "Operator macro declarations"): 'consteval name!(params) =
// impl;' declares a function 'consteval decltype(auto) name(params);' (the
// parser's rewrite) with a TIMacroAttr. A name whose lookup finds such
// functions (or, unqualified, finds nothing: argument-dependent lookup may
// find them) is an expression macro: the arguments are parsed as expressions,
// ordinary overload resolution selects a declaration (the object is the first
// argument of a receiver call; nothing is converted or evaluated), and the
// implementation is called like a raw-token macro on the tokens as written;
// its expansion is parsed as one expression. A declaration is a candidate
// only for its own call form (with or without a receiver).
//
// Explicit template arguments name<args>!(...) (T2-TMPLNAME, GCC M8 and
// cp_raw_macro_template_id): the call is an expression macro call whose
// overload resolution takes the arguments (deduction completes the rest, as
// for any call), unless the name denotes raw-token macro templates and no
// expression macros: then it calls the specialization of those templates
// that the arguments name, every template argument given (template argument
// deduction does not apply to raw-token macros).
//
//===----------------------------------------------------------------------===//

#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclFriend.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Expr.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/PrettyPrinter.h"
#include "clang/AST/Reflection.h"
#include "clang/AST/SpliceSpecifier.h"
#include "clang/AST/TokenInjectionDump.h"
#include "clang/AST/TokenSequence.h"
#include "clang/Sema/Overload.h"
#include "clang/Sema/SemaReflection.h"
#include "clang/Basic/DiagnosticSema.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Sema/DeclSpec.h"
#include "clang/Sema/EnterExpressionEvaluationContext.h"
#include "clang/Sema/Initialization.h"
#include "clang/Sema/Lookup.h"
#include "clang/Sema/MandatedEvaluation.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaTokenInjection.h"
#include "clang/Sema/TokenInjectionHandler.h"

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

/// The macro attribute of \p D (through a using-declaration, of the pattern
/// of a function template), or null if \p D is no expression or operator
/// macro.
static const TIMacroAttr *macroAttr(const NamedDecl *D) {
  D = D->getUnderlyingDecl();
  if (const auto *FTD = dyn_cast<FunctionTemplateDecl>(D))
    D = FTD->getTemplatedDecl();
  const auto *FD = dyn_cast<FunctionDecl>(D);
  return FD ? FD->getAttr<TIMacroAttr>() : nullptr;
}

static bool isExpressionMacro(const NamedDecl *D) { return macroAttr(D); }

/// Whether \p D is a function template whose specializations are raw-token
/// macros.
static bool isRawMacroTemplate(const NamedDecl *D) {
  const auto *FTD = dyn_cast<FunctionTemplateDecl>(D->getUnderlyingDecl());
  return FTD && isRawMacroFunction(FTD->getTemplatedDecl());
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
    // Member functions are ignored unless one is a static raw-token macro
    // (which the caller rejects: macros are not members).
    NamedDecl *First = (*R.begin())->getUnderlyingDecl();
    if (!First->getDeclContext()->isRecord() ||
        llvm::any_of(R, isRawMacroFunction) ||
        llvm::any_of(R, isExpressionMacro))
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

/// The macros named \p Name that \p RD or one of its bases declares as
/// friends, added to \p R (GCC cp_macro_friend_macros): the raw-token
/// macros and the receiver expression macros, or with \p AnyForm the
/// expression macros of every form.
static void addFriendMacros(Sema &S, SourceLocation Loc, CXXRecordDecl *RD,
                            DeclarationName Name, LookupResult &R,
                            llvm::SmallPtrSetImpl<const Decl *> &Seen,
                            bool AnyForm = false) {
  if (!RD || !S.isCompleteType(Loc, S.Context.getCanonicalTagType(RD)))
    return;
  RD = RD->getDefinition();
  if (!RD || !Seen.insert(RD).second)
    return;
  for (FriendDecl *F : RD->friends()) {
    NamedDecl *D = F->getFriendDecl();
    const TIMacroAttr *A = D ? macroAttr(D) : nullptr;
    if (D && D->getDeclName() == Name &&
        (isRawMacroFunction(D) ||
         (A && (AnyForm || A->getMacroForm() == TIMacroAttr::ReceiverForm))) &&
        Seen.insert(D->getCanonicalDecl()).second)
      R.addDecl(D);
  }
  for (const CXXBaseSpecifier &B : RD->bases())
    addFriendMacros(S, Loc, B.getType()->getAsCXXRecordDecl(), Name, R, Seen,
                    AnyForm);
}

/// C::name!(...) for a class C without a receiver (GCC round 3): the macros
/// that C or one of its bases declares as friends under the name, every
/// form. False if \p SS names no class; otherwise true, with the macros in
/// \p R, or \p Failed after a diagnostic (none, or both kinds).
static bool lookupClassFriendMacros(Sema &S, const CXXScopeSpec &SS,
                                    LookupResult &R, bool &Failed) {
  Failed = false;
  auto *RD = dyn_cast_or_null<CXXRecordDecl>(S.computeDeclContext(SS, false));
  if (!RD)
    return false;
  SourceLocation Loc = R.getNameLoc();
  LookupResult F(S, R.getLookupNameInfo(), Sema::LookupOrdinaryName);
  F.suppressDiagnostics();
  llvm::SmallPtrSet<const Decl *, 8> Seen;
  addFriendMacros(S, Loc, RD, R.getLookupName(), F, Seen, /*AnyForm=*/true);
  if (F.empty()) {
    S.Diag(Loc, diag::err_ti_macro_no_friend_macro)
        << RD << R.getLookupName();
    Failed = true;
    return true;
  }
  if (llvm::any_of(F, isRawMacroFunction) &&
      llvm::any_of(F, isExpressionMacro)) {
    S.Diag(Loc, diag::err_ti_macro_friend_both) << RD << R.getLookupName();
    Failed = true;
    return true;
  }
  R.clear();
  for (NamedDecl *D : F)
    R.addDecl(D);
  R.resolveKind();
  return true;
}

/// The type of the object of a receiver call; with '->', of what it points
/// to, through operator-> (errors there are the expansion's to report). Null
/// if there is none.
static QualType receiverObjectType(Sema &S, Scope *Sc, SourceLocation Loc,
                                   const SemaTokenInjection::MacroReceiver &R) {
  if (!R.Object)
    return QualType();
  if (!R.IsArrow)
    return R.Object->getType().getNonReferenceType();
  Sema::TentativeAnalysisScope Trap(S);
  ParsedType ObjectType;
  bool MayBePseudoDestructor = false;
  ExprResult Base = S.ActOnStartCXXMemberReference(
      Sc, R.Object, Loc, tok::arrow, ObjectType, MayBePseudoDestructor);
  if (Base.isInvalid() || !ObjectType)
    return QualType();
  return ObjectType.get();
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
  QualType ObjTy = receiverObjectType(S, Sc, Loc, Recv);
  CXXRecordDecl *RD = ObjTy.isNull() ? nullptr : ObjTy->getAsCXXRecordDecl();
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
  if (F.empty()) {
    // obj.C::name!: the friends of C are meant (GCC).
    if (Qual) {
      S.Diag(Loc, diag::err_ti_macro_no_friend_macro)
          << Qual << R.getLookupName();
      Failed = true;
    }
    return false;
  }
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

/// Whether \p T is std::meta::token_sequence (cv-qualified or not).
static bool isTokenSequenceType(Sema &S, QualType T) {
  const auto *RD = T->getAsCXXRecordDecl();
  if (!RD || !RD->getIdentifier() ||
      !RD->getIdentifier()->isStr("token_sequence"))
    return false;
  NamespaceDecl *Meta = S.lookupStdMetaNamespace();
  return Meta &&
         RD->getDeclContext()->getEnclosingNamespaceContext()->Equals(Meta);
}

/// Whether \p VD is a variable that name! expands (GCC: VAR_P, so not a
/// parameter): of type token_sequence, or in a template of a dependent type.
static bool isSequenceVariable(Sema &S, const VarDecl *VD) {
  if (isa<ParmVarDecl, ImplicitParamDecl>(VD))
    return false;
  QualType T = VD->getType();
  return T->isDependentType() || isTokenSequenceType(S, T);
}

/// The static token_sequence data member \p Name of the class of the object
/// of \p Recv, or null (GCC: lookup_member without access checking).
static VarDecl *
sequenceMember(Sema &S, Scope *Sc, DeclarationNameInfo NameInfo,
               const SemaTokenInjection::MacroReceiver &Recv) {
  SourceLocation Loc = NameInfo.getLoc();
  QualType ObjTy = receiverObjectType(S, Sc, Loc, Recv);
  CXXRecordDecl *RD = ObjTy.isNull() ? nullptr : ObjTy->getAsCXXRecordDecl();
  if (!RD || !S.isCompleteType(Loc, ObjTy))
    return nullptr;
  LookupResult M(S, NameInfo, Sema::LookupMemberName);
  M.suppressDiagnostics();
  if (!S.LookupQualifiedName(M, RD))
    return nullptr;
  auto *VD = M.getAsSingle<VarDecl>();
  return VD && VD->isStaticDataMember() && isTokenSequenceType(S, VD->getType())
             ? VD
             : nullptr;
}

/// The value of the token sequence variable \p Var named at \p NameLoc in
/// \p Site (GCC cp_parser_seq_var: constant evaluation of the variable, no
/// odr-use).
static const TokenSequence *evaluateSequenceVariable(Sema &S, VarDecl *Var,
                                                     SourceLocation NameLoc,
                                                     SourceRange Site) {
  const VarDecl *Def = nullptr;
  const Expr *Init = Var->getAnyInitializer(Def);
  if (Var->getType()->isDependentType() ||
      (Init && (Init->isValueDependent() || Init->isTypeDependent()))) {
    S.Diag(NameLoc, diag::err_ti_seq_var_dependent)
        << Var->getName() << Var << Site;
    return nullptr;
  }
  // As a use that is not an odr-use: a static data member of a class template
  // specialization or a variable template specialization is instantiated.
  S.MarkAnyDeclReferenced(NameLoc, Var, /*MightBeOdrUse=*/false);
  Init = Var->getAnyInitializer(Def);
  const APValue *V = nullptr;
  if (Init && Def->isUsableInConstantExpressions(S.Context))
    V = Def->evaluateValue();
  if (const TokenSequence *Seq = V ? tokenSequenceOf(*V) : nullptr)
    return Seq;
  S.Diag(NameLoc, diag::err_ti_macro_not_constant) << Var->getDeclName()
                                                     << Site;
  S.Diag(Var->getLocation(), diag::note_declared_at);
  return nullptr;
}

//===----------------------------------------------------------------------===//
// Expression and operator macro declarations (T2-OPER)
//===----------------------------------------------------------------------===//

/// The function a reflection value designates, or null.
static const FunctionDecl *reflectedFunction(const APValue &V) {
  if (!V.isReflection() || !V.getReflection().isDeclaration())
    return nullptr;
  return dyn_cast<FunctionDecl>(V.getReflection().castAsDeclaration());
}

/// Checks the implementation \p Impl (a reflection) of the macro \p Macro
/// of form \p Form (GCC handle_macro_attribute): a dependent one is kept as
/// it is; otherwise it must designate a 'consteval' function callable as a
/// raw-token macro. Returns it as a ConstantExpr, or null after a
/// diagnostic.
static Expr *checkMacroImplementation(Sema &S, const FunctionDecl *Macro,
                                      unsigned Form, Expr *Impl) {
  if (Impl->containsErrors())
    return nullptr;
  if (Impl->isValueDependent() || Impl->isTypeDependent() ||
      Impl->isInstantiationDependent())
    return Impl;
  Expr::EvalResult R;
  const FunctionDecl *FD = nullptr;
  if (Impl->EvaluateAsConstantExpr(R, S.Context))
    FD = reflectedFunction(R.Val);
  if (!FD || !isRawMacroFunction(FD)) {
    S.Diag(Impl->getExprLoc(), diag::err_ti_macro_decl_bad_impl)
        << (Form == TIMacroAttr::OperatorForm) << Macro
        << Impl->getSourceRange();
    if (FD)
      S.Diag(FD->getLocation(), diag::note_declared_at);
    return nullptr;
  }
  return ConstantExpr::Create(S.Context, Impl, R.Val);
}

void SemaTokenInjection::ActOnMacroDeclaration(FunctionDecl *FD, unsigned Form,
                                               Expr *Impl) {
  Expr *Checked =
      Impl ? checkMacroImplementation(SemaRef, FD, Form, Impl) : nullptr;
  FD->addAttr(TIMacroAttr::CreateImplicit(getASTContext(), Checked, Form,
                                          FD->getLocation()));
}

void SemaTokenInjection::instantiateMacroAttr(
    const MultiLevelTemplateArgumentList &Args, const TIMacroAttr *A,
    Decl *New) {
  auto *FD = dyn_cast<FunctionDecl>(New);
  if (!FD || FD->hasAttr<TIMacroAttr>())
    return;
  Expr *Impl = A->getImpl();
  if (Impl && Impl->isInstantiationDependent()) {
    EnterExpressionEvaluationContext Eval(
        SemaRef, Sema::ExpressionEvaluationContext::ConstantEvaluated);
    ExprResult Subst = SemaRef.SubstExpr(Impl, Args);
    Impl = Subst.isInvalid()
               ? nullptr
               : checkMacroImplementation(SemaRef, FD, A->getForm(),
                                          Subst.get());
  }
  FD->addAttr(TIMacroAttr::CreateImplicit(getASTContext(), Impl, A->getForm(),
                                          A->getRange()));
}

FunctionDecl *
SemaTokenInjection::getMacroImplementation(const FunctionDecl *FD) const {
  const auto *A = FD->getAttr<TIMacroAttr>();
  const auto *CE = A ? dyn_cast_or_null<ConstantExpr>(A->getImpl()) : nullptr;
  if (!CE || !CE->hasAPValueResult())
    return nullptr;
  return const_cast<FunctionDecl *>(reflectedFunction(CE->getAPValueResult()));
}

bool SemaTokenInjection::diagnoseMacroUse(const NamedDecl *D,
                                          SourceLocation Loc, bool Rewritten) {
  const auto *FD = dyn_cast<FunctionDecl>(D);
  const TIMacroAttr *A = FD ? FD->getAttr<TIMacroAttr>() : nullptr;
  if (!A)
    return false;
  // The operator macro selected for the operator expression being built: the
  // parser expands it (T2-OPER-FORM). (Another use while it is built, such as
  // one in an instantiation it causes, is at another location.)
  if (OperatorMacroScope *Scope = InnermostOperatorMacro;
      Scope && !Scope->Selected && !Rewritten &&
      (Scope->OpLoc.isInvalid() || Loc == Scope->OpLoc) &&
      A->getMacroForm() == TIMacroAttr::OperatorForm) {
    Scope->Selected = const_cast<FunctionDecl *>(FD);
    return true;
  }
  Diag(Loc, diag::err_ti_macro_expr_use)
      << FD << FD->getNameAsString()
      << (A->getMacroForm() == TIMacroAttr::OperatorForm);
  return true;
}

std::optional<ExprResult>
SemaTokenInjection::reflectMacroName(SourceLocation CaretCaretLoc,
                                     SourceRange Range,
                                     const LookupResult &Found) {
  if (!llvm::any_of(Found, isExpressionMacro))
    return std::nullopt;
  // GCC: a name with more than one macro declaration, or a macro declaration
  // and other functions, is ambiguous like an overloaded function name.
  // (Count the declarations: LookupResult calls a lone function template, a
  // macro with a template-head or abbreviated parameters, overloaded.)
  if (!llvm::hasSingleElement(Found)) {
    Diag(Found.getNameLoc(), diag::err_ti_macro_reflect_ambiguous)
        << Found.getLookupName() << Range;
    return ExprError();
  }
  NamedDecl *D = (*Found.begin())->getUnderlyingDecl();
  if (auto *FTD = dyn_cast<FunctionTemplateDecl>(D))
    D = FTD->getTemplatedDecl();
  auto *FD = cast<FunctionDecl>(D);
  if (FunctionDecl *Impl = getMacroImplementation(FD))
    return SemaRef.Reflection().BuildCXXReflectExpr(
        CaretCaretLoc, Range, Impl, /*IsReflectionName=*/false,
        /*IsQualified=*/false);
  // A dependent implementation is the reflection as written; an erroneous
  // one has been diagnosed.
  Expr *Impl = FD->getAttr<TIMacroAttr>()->getImpl();
  return Impl ? ExprResult(Impl) : ExprError();
}

/// The first argument of a receiver call for the selection of an expression
/// macro: the object, for '->' what it points to (through operator->, GCC).
static Expr *receiverArgument(Sema &S, Scope *Sc, SourceLocation Loc,
                              const SemaTokenInjection::MacroReceiver &R) {
  if (!R.IsArrow)
    return R.Object;
  ParsedType ObjectType;
  bool MayBePseudoDestructor = false;
  ExprResult Base = S.ActOnStartCXXMemberReference(
      Sc, R.Object, Loc, tok::arrow, ObjectType, MayBePseudoDestructor);
  if (Base.isInvalid())
    return nullptr;
  ExprResult Deref = S.CreateBuiltinUnaryOp(Loc, UO_Deref, Base.get());
  return Deref.isInvalid() ? nullptr : Deref.get();
}

/// Selects the expression macro \p Name called with \p Args (after the
/// object of \p Recv) among the functions \p R found and, if \p ADL, those
/// argument-dependent lookup finds (GCC cp_macro_expr_select,
/// cp_macro_filter_form), with the explicit template arguments
/// \p TemplateArgs if not null. Returns the selected macro, or null after a
/// diagnostic.
static FunctionDecl *
selectExpressionMacro(Sema &S, Scope *Sc, LookupResult &R, bool ADL,
                      const TemplateArgumentListInfo *TemplateArgs,
                      const SemaTokenInjection::MacroReceiver *Recv,
                      ArrayRef<Expr *> Args) {
  SourceLocation Loc = R.getNameLoc();
  DeclarationName Name = R.getLookupName();
  SmallVector<Expr *, 8> CallArgs;
  if (Recv) {
    Expr *Obj = receiverArgument(S, Sc, Loc, *Recv);
    if (!Obj)
      return nullptr;
    CallArgs.push_back(Obj);
  }
  CallArgs.append(Args.begin(), Args.end());

  unsigned Want =
      Recv ? TIMacroAttr::ReceiverForm : TIMacroAttr::PlainForm;
  LookupResult F(S, R.getLookupNameInfo(), Sema::LookupOrdinaryName);
  F.suppressDiagnostics();
  bool OtherForm = false;
  auto Consider = [&](NamedDecl *D) {
    if (const TIMacroAttr *A = macroAttr(D); A && A->getForm() != Want) {
      OtherForm = true;
      return;
    }
    F.addDecl(D);
  };
  for (NamedDecl *D : R)
    Consider(D);
  if (ADL) {
    ADLResult Found;
    S.ArgumentDependentLookup(Name, Loc, CallArgs, Found);
    for (NamedDecl *D : Found)
      Consider(D);
  }
  F.resolveKind();
  // With template arguments any functions found select (GCC: name<args>!
  // is always an expression macro call); what they select must be a macro.
  if (F.empty() || (!TemplateArgs && !llvm::any_of(F, isExpressionMacro))) {
    if (OtherForm)
      S.Diag(Loc, diag::err_ti_macro_expr_other_form)
          << Name.getAsString() << (Want == TIMacroAttr::PlainForm ? 0 : 1);
    else
      S.Diag(Loc, diag::err_undeclared_var_use) << Name;
    return nullptr;
  }

  OverloadCandidateSet CS(Loc, OverloadCandidateSet::CSK_Normal);
  // (The overload machinery takes the arguments as modifiable.)
  TemplateArgumentListInfo Explicit;
  if (TemplateArgs)
    Explicit = *TemplateArgs;
  S.AddOverloadedCallCandidates(F, TemplateArgs ? &Explicit : nullptr,
                                CallArgs, CS);
  OverloadCandidateSet::iterator Best;
  switch (CS.BestViableFunction(S, Loc, Best)) {
  case OR_Success:
    break;
  case OR_Ambiguous:
    CS.NoteCandidates(
        PartialDiagnosticAt(Loc,
                            S.PDiag(diag::err_ti_macro_expr_ambiguous) << Name),
        S, OCD_AmbiguousCandidates, CallArgs);
    return nullptr;
  case OR_No_Viable_Function:
  case OR_Deleted:
    CS.NoteCandidates(
        PartialDiagnosticAt(Loc,
                            S.PDiag(diag::err_ti_macro_expr_no_match) << Name),
        S, OCD_AllCandidates, CallArgs);
    return nullptr;
  }
  FunctionDecl *FD = Best->Function;
  if (!FD->hasAttr<TIMacroAttr>()) {
    S.Diag(Loc, diag::err_ti_macro_expr_selects_function)
        << Name.getAsString() << FD;
    S.Diag(FD->getLocation(), diag::note_declared_at);
    return nullptr;
  }
  return FD;
}

bool SemaTokenInjection::canBeMacroTemplateName(Scope *Sc,
                                                IdentifierInfo *Name,
                                                SourceLocation NameLoc) {
  LookupResult R(SemaRef, DeclarationNameInfo(Name, NameLoc),
                 Sema::LookupOrdinaryName);
  R.suppressDiagnostics();
  if (!SemaRef.LookupName(R, Sc) || !R.isSingleResult())
    return true;
  NamedDecl *D = R.getFoundDecl()->getUnderlyingDecl();
  return !isa<ValueDecl>(D) || isa<FunctionDecl, UnresolvedUsingValueDecl>(D);
}

SemaTokenInjection::MacroNameKind SemaTokenInjection::classifyMacroName(
    Scope *Sc, CXXScopeSpec &SS, IdentifierInfo *Name, SourceLocation NameLoc,
    VarDecl *&Var) {
  Sema &S = SemaRef;
  Var = nullptr;
  if (SS.isInvalid())
    return MacroNameKind::None;
  LookupResult R(S, DeclarationNameInfo(Name, NameLoc),
                 Sema::LookupOrdinaryName);
  R.suppressDiagnostics();
  if (!S.LookupParsedName(R, Sc, &SS, /*ObjectType=*/QualType()) ||
      R.isAmbiguous())
    return MacroNameKind::None;
  if (auto *VD = R.getAsSingle<VarDecl>()) {
    if (!isSequenceVariable(S, VD))
      return MacroNameKind::None;
    Var = VD;
    return MacroNameKind::SequenceVariable;
  }
  if (foundFunctions(R) && llvm::any_of(R, isExpressionMacro))
    return MacroNameKind::ExpressionMacro;
  if (foundFunctions(R) && llvm::any_of(R, isRawMacroFunction))
    return MacroNameKind::RawMacro;
  return MacroNameKind::None;
}

const TokenSequence *SemaTokenInjection::ActOnSequenceVariable(
    CXXScopeSpec &SS, VarDecl *Var, SourceLocation NameLoc, SourceRange Site) {
  // Reported also in a tentative analysis, as for a macro call.
  Sema::NonSFINAEContext Reported(SemaRef);
  const TokenSequence *Expansion =
      evaluateSequenceVariable(SemaRef, Var, NameLoc, Site);
  // The expansion log (GCC "macro:variable").
  if (TokenInjectionDump *Dump = getInjectionDump(); Dump && Expansion)
    Dump->record(Dump->levelOf(NameLoc), "macro:variable",
                 Var->getQualifiedNameAsString(), /*Target=*/"", NameLoc,
                 /*Extra=*/"", Expansion);
  return Expansion;
}

SemaTokenInjection::MacroExpansion SemaTokenInjection::ActOnMacroCall(
    Scope *Sc, CXXScopeSpec &SS, IdentifierInfo *Name, SourceLocation NameLoc,
    const TemplateArgumentListInfo *TemplateArgs, const MacroReceiver *Receiver,
    ArrayRef<Token> Args, bool Bracketless,
    SourceRange Site, MacroArgumentParser ParseArguments) {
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
  bool FromFriends = false;
  // An unqualified name that finds nothing: expression macros found by
  // argument-dependent lookup (GCC: decided by name lookup alone).
  bool ADLOnly = false;
  // In template code parsed at an instantiation, what depends on a template
  // parameter is decided with the known arguments where they decide it
  // (substituteKnown, T3-DEPMAC); the rest waits as below.
  MacroReceiver KnownReceiver;
  if (Receiver && Receiver->Object->isTypeDependent()) {
    KnownReceiver = *Receiver;
    KnownReceiver.Object = substituteKnown(Receiver->Object);
    Receiver = &KnownReceiver;
  }
  TemplateArgumentListInfo KnownTemplateArgs;
  if (TemplateArgs &&
      llvm::any_of(TemplateArgs->arguments(),
                   [](const TemplateArgumentLoc &A) {
                     return A.getArgument().isInstantiationDependent();
                   }) &&
      substituteKnown(*TemplateArgs, KnownTemplateArgs))
    TemplateArgs = &KnownTemplateArgs;
  // A receiver of a dependent type: the friend macros of its class come
  // first, so nothing is decided before the instantiation (GCC).
  if (Receiver && !Receiver->Object) {
    R.suppressDiagnostics();
    return MacroExpansion::dependent(/*IsExpression=*/false);
  }
  if (Receiver && lookupFriendMacros(S, Sc, SS, *Receiver, R, Failed)) {

    CallSS = &NoSS;
    FromFriends = true;
  } else if (Failed) {
    return {};
  } else if (!Receiver && SS.isNotEmpty() && S.isDependentScopeSpecifier(SS) &&
             !substituteKnown(SS)) {
    // P::name!(...) with a dependent class waits (GCC).
    return MacroExpansion::dependent(/*IsExpression=*/false);
  } else if (!Receiver && SS.isNotEmpty() &&
             lookupClassFriendMacros(S, SS, R, Failed)) {
    if (Failed)
      return {};
    CallSS = &NoSS;
    FromFriends = true;
  } else {
    bool Found = lookupMacro(S, Sc, SS, R);
    // Macros are declared at namespace scope; a static member function
    // written as a raw-token macro is an error (GCC).
    if (Found && SS.isEmpty() &&
        (*R.begin())->getUnderlyingDecl()->getDeclContext()->isRecord()) {
      R.suppressDiagnostics();
      NamedDecl *M = (*R.begin())->getUnderlyingDecl();
      Diag(NameLoc, diag::err_ti_macro_member_function) << M;
      Diag(M->getLocation(), diag::note_ti_macro_member_function);
      return {};
    }
    // obj.name! where no raw-token macro is found: a static token_sequence
    // member of the class of the object.
    if (Bracketless && Receiver && SS.isEmpty() && !TemplateArgs &&
        S.getLangOpts().getMacroLookup() !=
            LangOptions::MacroLookupKind::Lexical &&
        !(Found && (llvm::any_of(R, isRawMacroFunction) ||
                    llvm::any_of(R, isExpressionMacro)))) {
      if (VarDecl *Member = sequenceMember(S, Sc, R.getLookupNameInfo(),
                                           *Receiver)) {
        R.suppressDiagnostics();
        return {evaluateSequenceVariable(S, Member, NameLoc, Site),
                /*KeepsReceiver=*/true};
      }
    }
    if (!Found) {
      if (R.isAmbiguous())
        return {};
      R.suppressDiagnostics();
      // Template code that waits looks up names as of the point where it
      // started to wait (R2): a raw-token macro declared after it is
      // diagnosed as such (GCC).
      if (hasActiveLookupMark()) {
        LookupResult Later(S, R.getLookupNameInfo(), Sema::LookupOrdinaryName);
        Later.suppressDiagnostics();
        bool FoundLater;
        {
          LookupMarkScope Unlimited(*this, /*Mark=*/0);
          FoundLater = lookupMacro(S, Sc, SS, Later);
        }
        if (FoundLater)
          if (auto It = llvm::find_if(Later, isRawMacroFunction);
              It != Later.end()) {
            Diag(NameLoc, diag::err_ti_macro_after_template) << Name;
            Diag((*It)->getLocation(), diag::note_ti_macro_after_template);
            return {};
          }
      }
      if (R.empty() && SS.isEmpty() && (Receiver || !Args.empty()) &&
          S.getLangOpts().getMacroLookup() !=
              LangOptions::MacroLookupKind::Lexical) {
        ADLOnly = true;
      } else {
        if (R.empty())
          Diag(NameLoc, diag::err_undeclared_var_use) << Name;
        else
          Diag(NameLoc, diag::err_ti_macro_not_a_macro) << Name;
        return {};
      }
    }
  }

  // name<args>! where the name denotes no template is an error before the
  // arguments are parsed (GCC: the template-id of a non-template function
  // is not followed by '(').
  if (TemplateArgs && !ADLOnly && llvm::none_of(R, [](NamedDecl *D) {
        return isa<FunctionTemplateDecl>(D->getUnderlyingDecl());
      })) {
    R.suppressDiagnostics();
    Diag(NameLoc, diag::err_non_template_in_template_id)
        << Name
        << SourceRange(TemplateArgs->getLAngleLoc(),
                       TemplateArgs->getRAngleLoc());
    Diag((*R.begin())->getLocation(),
         diag::note_non_template_in_template_id_found);
    return {};
  }

  // name<args>! of raw-token macro templates: the templates whose template
  // parameters the arguments give all (defaulted ones and packs may be left
  // out), called with the arguments (GCC cp_raw_macro_template_id).
  bool RawTemplate = TemplateArgs && !ADLOnly &&
                     !llvm::any_of(R, isExpressionMacro) &&
                     llvm::any_of(R, isRawMacroTemplate);
  if (RawTemplate) {
    R.suppressDiagnostics();
    if (llvm::any_of(TemplateArgs->arguments(),
                     [](const TemplateArgumentLoc &A) {
                       return A.getArgument().isInstantiationDependent();
                     })) {
      return MacroExpansion::dependent(/*IsExpression=*/false);
    }
    LookupResult Given(S, R.getLookupNameInfo(), Sema::LookupOrdinaryName);
    Given.suppressDiagnostics();
    FunctionTemplateDecl *First = nullptr;
    for (NamedDecl *D : R) {
      if (!isRawMacroTemplate(D))
        continue;
      auto *FTD = cast<FunctionTemplateDecl>(D->getUnderlyingDecl());
      if (!First)
        First = FTD;
      if (TemplateArgs->size() >=
          FTD->getTemplateParameters()->getMinRequiredArguments())
        Given.addDecl(D);
    }
    if (Given.empty()) {
      Diag(NameLoc, diag::err_template_arg_list_different_arity)
          << /*too few*/ 0
          << (int)S.getTemplateNameKindForDiagnostics(TemplateName(First))
          << First;
      Diag(First->getLocation(), diag::note_template_decl_here);
      return {};
    }
    R.clear();
    for (NamedDecl *D : Given)
      R.addDecl(D);
    R.resolveKind();
  }

  // Expression macros: parse the arguments, select a declaration, and call
  // its implementation instead, as a raw-token macro. name<args>! is one
  // unless it names raw-token macro templates (GCC M8).
  SmallVector<Token, 8> ElementArgs;
  bool IsExpression =
      ADLOnly || (TemplateArgs && !RawTemplate) ||
      (llvm::any_of(R, isExpressionMacro) &&
       !(FromFriends && llvm::any_of(R, isRawMacroFunction)));
  if (IsExpression) {
    R.suppressDiagnostics();
    if (Receiver && !Receiver->Object)
      return MacroExpansion::dependent(/*IsExpression=*/true);
    SmallVector<Expr *, 4> ArgExprs;
    bool Parsed;
    if (ADLOnly) {
      // Only argument-dependent lookup can make this a call: if the
      // arguments are no expressions, the name is just undeclared.
      bool Suppressed = S.Diags.getSuppressAllDiagnostics();
      S.Diags.setSuppressAllDiagnostics(true);
      Parsed = ParseArguments(ArgExprs);
      S.Diags.setSuppressAllDiagnostics(Suppressed);
      if (!Parsed) {
        Diag(NameLoc, diag::err_undeclared_var_use) << Name;
        return {};
      }
    } else if (!ParseArguments(ArgExprs)) {
      return {};
    }
    // Pack arguments (T2-OPER-TMPL-PACK, GCC "use entities, not text"): in
    // template code parsed at an instantiation, the macro receives one
    // element token per substituted argument, pack or not, instead of the
    // tokens as written; elsewhere the call waits.
    bool PackArgs = llvm::any_of(
        ArgExprs, [](const Expr *E) { return isa<PackExpansionExpr>(E); });
    if (llvm::any_of(ArgExprs, [](const Expr *E) {
          return E->isTypeDependent() || E->containsErrors();
        })) {
      if (llvm::any_of(ArgExprs,
                       [](const Expr *E) { return E->containsErrors(); }))
        return {};
      SmallVector<Expr *, 4> Known;
      if (!substituteKnown(ArgExprs, Known, /*Evaluated=*/PackArgs))
        return MacroExpansion::dependent(/*IsExpression=*/true);
      ArgExprs.assign(Known.begin(), Known.end());
    }
    bool ADL = !FromFriends && SS.isEmpty() &&
               S.getLangOpts().getMacroLookup() !=
                   LangOptions::MacroLookupKind::Lexical;
    FunctionDecl *Macro = selectExpressionMacro(S, Sc, R, ADL, TemplateArgs,
                                                Receiver, ArgExprs);
    if (!Macro)
      return {};
    FunctionDecl *Impl = getMacroImplementation(Macro);
    // An erroneous implementation has been diagnosed at the declaration.
    if (!Impl)
      return {};
    R.clear();
    R.addDecl(Impl);
    R.resolveKind();
    CallSS = &NoSS;
    if (PackArgs) {
      makeElementTokens(ArgExprs, NameLoc, ElementArgs);
      Args = ElementArgs;
    }
  }

  const TokenSequence *Expansion = callMacro(
      Sc, R, *CallSS, Name, NameLoc, RawTemplate ? TemplateArgs : nullptr,
      Receiver ? Receiver->Tokens : ArrayRef<Token>(),
      Receiver && Receiver->IsArrow, Args, Site,
      IsExpression ? "macro:expr"
      : Receiver   ? "macro:receiver"
                   : "macro:raw");
  return {Expansion, /*KeepsReceiver=*/false, IsExpression};
}

SemaTokenInjection::MacroExpansion SemaTokenInjection::ActOnSpliceMacroCall(
    Scope *Sc, const SpliceSpecifier *Splice, StringRef Spelling,
    const MacroReceiver *Receiver, ArrayRef<Token> Args, SourceRange Site) {
  Sema &S = SemaRef;
  // As for the named calls (ActOnMacroCall): the errors are reported, also
  // in a tentative parse.
  Sema::NonSFINAEContext Reported(S);
  SourceLocation Loc = Splice->getBeginLoc();
  // Template code parsed at an instantiation: the known splice (T3-DEPMAC).
  if (Splice->isDependent() && !(Splice = substituteKnown(Splice)))
    return MacroExpansion::dependent(/*IsExpression=*/false);

  ReflectionValue RV;
  if (!S.Reflection().evaluateSpliceOperand(Splice, RV))
    return {};
  const ValueDecl *D = RV.isDeclaration() ? RV.castAsDeclaration() : nullptr;
  const auto *FD = dyn_cast_or_null<FunctionDecl>(D);
  if (!FD || Splice->isSpecialization() || !isRawMacroFunction(FD)) {
    Diag(Loc, diag::err_ti_macro_not_a_macro)
        << Spelling << Splice->getSourceRange();
    if (D)
      Diag(D->getLocation(), diag::note_declared_at);
    return {};
  }
  LookupResult R(S, DeclarationNameInfo(FD->getDeclName(), Loc),
                 Sema::LookupOrdinaryName);
  R.addDecl(const_cast<FunctionDecl *>(FD));
  R.resolveKind();
  CXXScopeSpec NoSS;
  return {callMacro(Sc, R, NoSS, FD->getDeclName(), Loc,
                    /*TemplateArgs=*/nullptr,
                    Receiver ? Receiver->Tokens : ArrayRef<Token>(),
                    Receiver && Receiver->IsArrow, Args, Site,
                    Receiver ? "macro:receiver" : "macro:raw")};
}

const TokenSequence *SemaTokenInjection::callMacro(
    Scope *Sc, LookupResult &R, CXXScopeSpec &CallSS, DeclarationName Name,
    SourceLocation NameLoc, const TemplateArgumentListInfo *TemplateArgs,
    ArrayRef<Token> ReceiverTokens, bool IsArrow,
    ArrayRef<Token> Args, SourceRange Site, StringRef DumpKind) {
  Sema &S = SemaRef;
  // The call is a constant expression of its own wherever it is written
  // (also in a template: the macro sees tokens, never dependent values).
  EnterExpressionEvaluationContext Eval(
      S, Sema::ExpressionEvaluationContext::ConstantEvaluated);
  SourceLocation Loc = Site.getBegin();
  ExprResult Recv = ActOnTokenSequenceLiteral(Loc, Site, ReceiverTokens, {});
  if (Recv.isInvalid())
    return nullptr;
  ExprResult ArgSeq = ActOnTokenSequenceLiteral(Loc, Site, Args, {});
  if (ArgSeq.isInvalid())
    return nullptr;
  QualType SeqTy = Recv.get()->getType();

  NamedDecl *First = (*R.begin())->getUnderlyingDecl();
  ExprResult Fn =
      First->getDeclContext()->isRecord()
          ? S.BuildPossibleImplicitMemberExpr(CallSS, SourceLocation(), R,
                                              TemplateArgs, Sc)
      : TemplateArgs
          ? S.BuildTemplateIdExpr(CallSS, SourceLocation(), R,
                                  /*RequiresADL=*/false, TemplateArgs)
          : S.BuildDeclarationNameExpr(CallSS, R, /*NeedsADL=*/false);
  if (Fn.isInvalid())
    return nullptr;
  Expr *CallArgs[] = {Recv.get(), ArgSeq.get()};
  ExprResult Call =
      S.BuildCallExpr(Sc, Fn.get(), NameLoc, CallArgs, Site.getEnd());
  // std::meta::macro_receiver_is_arrow() answers for this call while it is
  // evaluated (also in default arguments of the macro).
  MacroCallArrows.push_back(IsArrow);
  const TokenSequence *Expansion =
      evaluateMacroCall(Call, SeqTy, Name, NameLoc, Site, DumpKind);
  MacroCallArrows.pop_back();
  return Expansion;
}

void SemaTokenInjection::addNonMemberOperatorMacros(
    OverloadedOperatorKind Op, SourceLocation OpLoc, ArrayRef<Expr *> Args,
    OverloadCandidateSet &CandidateSet) {
  // Only for an expression the parser builds (the scope of the lookup is the
  // parser's current scope), and in the substitutions that probe which
  // operator macro known operands select (a scope for any operator,
  // T2-OPER-TMPL); elsewhere, such as in an instantiation, a macro is not
  // expanded.
  if (!InnermostOperatorMacro || (InnermostOperatorMacro->OpLoc.isValid() &&
                                  InnermostOperatorMacro->OpLoc != OpLoc))
    return;
  Sema &S = SemaRef;
  if (Scope *Sc = S.getCurScope()) {
    UnresolvedSet<16> Fns;
    S.LookupOverloadedOperatorName(Op, Sc, Fns);
    S.AddNonMemberOperatorCandidates(Fns, Args, CandidateSet);
  }
  S.AddArgumentDependentLookupCandidates(
      S.Context.DeclarationNames.getCXXOperatorName(Op), OpLoc, Args,
      /*ExplicitTemplateArgs=*/nullptr, CandidateSet);
}

const TokenSequence *SemaTokenInjection::ActOnOperatorMacro(
    Scope *Sc, FunctionDecl *Macro, ArrayRef<Token> Receiver,
    ArrayRef<Token> Args, SourceLocation OpLoc, SourceRange Site) {
  // As for the other macro calls (ActOnMacroCall): the errors of the
  // evaluation are reported, also in a tentative parse.
  Sema::NonSFINAEContext Reported(SemaRef);
  FunctionDecl *Impl = getMacroImplementation(Macro);
  // An erroneous implementation has been diagnosed at the declaration.
  if (!Impl)
    return nullptr;
  LookupResult R(SemaRef, DeclarationNameInfo(Impl->getDeclName(), OpLoc),
                 Sema::LookupOrdinaryName);
  R.addDecl(Impl);
  R.resolveKind();
  CXXScopeSpec NoSS;
  return callMacro(Sc, R, NoSS, Macro->getDeclName(), OpLoc,
                   /*TemplateArgs=*/nullptr, Receiver,
                   /*IsArrow=*/false, Args, Site, "macro:operator");
}

namespace {
/// Prints an element of a function parameter pack as GCC names the
/// instantiated parameters: name#index (display_string_of of an element
/// token).
class ElementPrinter : public PrinterHelper {
public:
  bool handledStmt(Stmt *S, raw_ostream &OS) override {
    const auto *DRE = dyn_cast<DeclRefExpr>(S);
    const auto *PVD =
        DRE ? dyn_cast<ParmVarDecl>(DRE->getDecl()) : nullptr;
    const auto *FD =
        PVD ? dyn_cast<FunctionDecl>(PVD->getDeclContext()) : nullptr;
    const FunctionDecl *Pattern =
        FD ? FD->getTemplateInstantiationPattern() : nullptr;
    if (!Pattern || !PVD->getIdentifier() ||
        llvm::none_of(Pattern->parameters(), [&](const ParmVarDecl *P) {
          return P->isParameterPack() &&
                 P->getIdentifier() == PVD->getIdentifier();
        }))
      return false;
    // The parameters a pack expands to are consecutive and have its name.
    unsigned I = PVD->getFunctionScopeIndex(), First = I;
    while (First && First <= FD->getNumParams() &&
           FD->getParamDecl(First - 1)->getIdentifier() ==
               PVD->getIdentifier())
      --First;
    OS << PVD->getName() << '#' << (I - First);
    return true;
  }
};
} // namespace

void SemaTokenInjection::makeElementTokens(ArrayRef<Expr *> Exprs,
                                           SourceLocation Loc,
                                           SmallVectorImpl<Token> &Out) {
  ASTContext &C = getASTContext();
  PrintingPolicy Policy(C.getLangOpts());
  ElementPrinter Printer;
  for (unsigned I = 0, N = Exprs.size(); I != N; ++I) {
    Expr *E = Exprs[I];
    SourceLocation ELoc = E->getBeginLoc().isValid() ? E->getBeginLoc() : Loc;
    if (I) {
      Token Comma;
      Comma.startToken();
      Comma.setKind(tok::comma);
      Comma.setLocation(ELoc);
      Comma.setLength(1);
      Out.push_back(Comma);
    }
    std::string Text;
    llvm::raw_string_ostream OS(Text);
    E->printPretty(OS, &Printer, Policy);
    Out.push_back(TokenSequence::makeElementToken(C, E, Text, ELoc));
  }
}

ExprResult
SemaTokenInjection::substituteOperator(SourceLocation OpLoc,
                                       ArrayRef<Expr *> Operands,
                                       llvm::function_ref<ExprResult()> Build) {
  Sema &S = SemaRef;
  // A probe (any operator) or no macros: as without token injection.
  if (!S.getLangOpts().ProcMacro || OpLoc.isInvalid() || Operands.empty() ||
      (InnermostOperatorMacro && InnermostOperatorMacro->OpLoc.isInvalid()))
    return Build();
  FunctionDecl *Macro;
  ExprResult Result;
  {
    OperatorMacroScope Scope(*this, OpLoc);
    Result = Build();
    Macro = Scope.getSelected();
  }
  if (!Macro)
    return Result;
  SourceRange Site(Operands.front()->getBeginLoc(),
                   Operands.back()->getEndLoc());
  if (Site.isInvalid())
    Site = SourceRange(OpLoc, OpLoc);
  SmallVector<Token, 1> Receiver;
  makeElementTokens(Operands.take_front(), OpLoc, Receiver);
  SmallVector<Token, 4> Args;
  makeElementTokens(Operands.drop_front(), OpLoc, Args);
  const TokenSequence *Expansion =
      ActOnOperatorMacro(/*S=*/nullptr, Macro, Receiver, Args, OpLoc, Site);
  if (!Expansion)
    return ExprError();
  sema::TokenInjectionHandler *H = requireTokenInjectionHandler(OpLoc);
  if (!H)
    return ExprError();
  // One expression where the substitution is, as GCC's late parse without
  // template parameter bindings.
  InjectionSite At;
  At.Context = S.CurContext;
  At.Loc = OpLoc;
  return H->InjectExpressionAtInstantiation(Expansion, Site, At);
}

bool SemaTokenInjection::isTokenSequenceType(QualType T) {
  return ::isTokenSequenceType(SemaRef, T);
}

const TokenSequence *SemaTokenInjection::evaluateMacroCall(
    ExprResult Call, QualType SeqTy, DeclarationName Name,
    SourceLocation NameLoc, SourceRange Site, StringRef DumpKind,
    StringRef DumpTarget, const InjectionSource *Source) {
  Sema &S = SemaRef;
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
  if (Source)
    Opts.Source = *Source;
  Opts.Accept = [](const sema::MandatedEvaluation &E) {
    return E.isConstant() && tokenSequenceOf(E.Val);
  };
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
  if (TokenInjectionDump *CF = getClassFinalDump())
    CF->noteInjectionBy(
        Site.getBegin(),
        Macro ? TokenInjectionDump::metafunctionName(Macro)
              : Name.getAsString(),
        /*Decorated=*/nullptr);
  if (Dump)
    Dump->record(DumpLevel, DumpKind,
                 Macro ? Macro->getQualifiedNameAsString() : Name.getAsString(),
                 DumpTarget, NameLoc, /*Extra=*/"", Expansion);
  return Expansion;
}
