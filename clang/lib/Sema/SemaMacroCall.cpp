//===--- SemaMacroCall.cpp - Raw-token macro calls name!(...) -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The Sema part of a raw-token macro call name!(...): the lookup of
// the macro, the call name(receiver, args) with two std::meta::token_sequence
// arguments that hold the tokens as written, and its constant evaluation. The
// parser splices the expansion into the token stream (ParseMacroCall.cpp).
//
// The rules: a macro is whatever ordinary
// overload resolution selects for the two arguments, if it is 'consteval';
// the result converts to token_sequence as by 'return'; no argument-dependent
// lookup; an unqualified name that finds something other than functions (a
// local variable, a data member, a type) ignores it and takes the functions
// of the innermost enclosing namespace that has functions of that name.
//
// A receiver call obj.name!(...) looks first at the macros that the
// class of the object (of what it points to, with '->') or one of its bases
// declares as friends under that name; obj.C::name!(...) at those of C, a
// base of that class. Under -fmacro-lookup=lexical the object plays no part.
//
// Without a bracket:
// name! whose name a token sequence variable is (by ordinary lookup) is
// replaced by the variable's value, with or without a bracket after it;
// name! of a raw-token macro is name!(); obj.name! is obj.name!(), and if no
// macro of that name is found, a static token_sequence member name of the
// class of the object replaces name! (the receiver stays).
//
// Expression and operator macros: 'consteval name!(params) = impl;'
// declares a function 'consteval decltype(auto) name(params);' (the
// parser's rewrite) with a TIMacroAttr. A name whose lookup finds such
// functions (or, unqualified, finds nothing: argument-dependent lookup may
// find them) is an expression macro: the arguments are parsed as expressions,
// ordinary overload resolution selects a declaration (the object is the first
// argument of a receiver call; nothing is converted or evaluated), and the
// implementation is called like a raw-token macro on the tokens as written;
// its expansion is parsed as one expression. A declaration is a candidate
// only for its own call form (with or without a receiver).
//
// Explicit template arguments name<args>!(...): the call is an expression macro
// call whose overload resolution takes the arguments (deduction completes the
// rest, as for any call), unless the name denotes raw-token macro templates and
// no expression macros: then it calls the specialization of those templates
// that the arguments name, every template argument given (template argument
// deduction does not apply to raw-token macros).
//
//===----------------------------------------------------------------------===//

#include "clang/AST/ASTContext.h"
#include "clang/AST/ASTLambda.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclFriend.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/DynamicRecursiveASTVisitor.h"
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
#include "clang/Basic/SourceManager.h"
#include "clang/Lex/Lexer.h"
#include "clang/Sema/DeclSpec.h"
#include "clang/Sema/EnterExpressionEvaluationContext.h"
#include "clang/Sema/Initialization.h"
#include "clang/Sema/Lookup.h"
#include "clang/Sema/MandatedEvaluation.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaTokenInjection.h"
#include "clang/Sema/TokenInjectionHandler.h"
#include "llvm/Support/SaveAndRestore.h"

using namespace clang;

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

/// Whether \p Name is that of the macros called name!, "name!".
static bool isBangName(DeclarationName Name) {
  const IdentifierInfo *II = Name.getAsIdentifierInfo();
  return II && II->getName().ends_with("!");
}

/// Whether a macro declaration of \p Form named \p Name is one declared
/// without '!': of that form, or of the receiver form under its own name
/// (those called with '!' are declared as "name!").
static bool isPlainForm(unsigned Form, DeclarationName Name) {
  return Form == TIMacroAttr::NoBangForm ||
         (Form == TIMacroAttr::ReceiverForm && !isBangName(Name));
}

/// Whether \p D is a macro declared without '!' (or a template of one).
static bool isPlainMacro(const NamedDecl *D) {
  const TIMacroAttr *A = macroAttr(D);
  return A && isPlainForm(A->getMacroForm(), D->getDeclName());
}

/// Whether \p D is a macro declared without '!' with a 'this' parameter.
static bool isPlainReceiverMacro(const NamedDecl *D) {
  return isPlainMacro(D) &&
         macroAttr(D)->getMacroForm() == TIMacroAttr::ReceiverForm;
}

/// The form of the declarations a call chooses among: with a receiver, the
/// receiver form; otherwise those called name!, or, when lookup found macros
/// declared without '!', those.
static unsigned callForm(const LookupResult &R, bool Receiver) {
  if (Receiver)
    return TIMacroAttr::ReceiverForm;
  return llvm::any_of(R, isPlainMacro) ? TIMacroAttr::NoBangForm
                                       : TIMacroAttr::PlainForm;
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

/// Whether \p T is std::meta::token_sequence (cv-qualified or not). By its
/// names, not by lookup: a translation unit that imports a module whose
/// interface includes <meta> need not see std::meta itself.
static bool isTokenSequenceType(Sema &, QualType T) {
  const auto *RD = T->getAsCXXRecordDecl();
  if (!RD || !RD->getIdentifier() ||
      !RD->getIdentifier()->isStr("token_sequence"))
    return false;
  const DeclContext *DC = RD->getDeclContext();
  while (DC->isInlineNamespace())
    DC = DC->getParent();
  const auto *Meta = dyn_cast<NamespaceDecl>(DC);
  if (!Meta || !Meta->getIdentifier() || !Meta->getIdentifier()->isStr("meta"))
    return false;
  DC = Meta->getParent();
  while (DC->isInlineNamespace())
    DC = DC->getParent();
  return DC->isStdNamespace();
}

//===----------------------------------------------------------------------===//
// Expression and operator macro declarations
//===----------------------------------------------------------------------===//

/// The function a reflection value designates, or null.
static const FunctionDecl *reflectedFunction(const APValue &V) {
  if (!V.isReflection() || !V.getReflection().isDeclaration())
    return nullptr;
  return dyn_cast<FunctionDecl>(V.getReflection().castAsDeclaration());
}

/// The function the implementation \p Impl of a macro names (`= impl`):
/// resolved as a name, through using-declarations too; of an
/// overload set, the one callable as a raw-token macro (two token sequences).
static const FunctionDecl *namedImplementation(Sema &S, Expr *Impl) {
  Expr *E = Impl->IgnoreParens();
  if (auto *DRE = dyn_cast<DeclRefExpr>(E))
    return dyn_cast<FunctionDecl>(DRE->getDecl());
  if (auto *ME = dyn_cast<MemberExpr>(E))
    return dyn_cast<FunctionDecl>(ME->getMemberDecl());
  auto *OE = dyn_cast<OverloadExpr>(E);
  if (!OE)
    return nullptr;
  if (OE->hasExplicitTemplateArgs())
    return S.ResolveSingleFunctionTemplateSpecialization(OE);
  const FunctionDecl *Found = nullptr;
  for (NamedDecl *D : OE->decls()) {
    if (!isRawMacroFunction(D))
      continue;
    if (Found)
      return nullptr;
    Found = cast<FunctionDecl>(D->getUnderlyingDecl());
  }
  return Found;
}

/// Checks the implementation \p Impl (a name, or a reflection) of the macro \p
/// Macro of form \p Form: a dependent one is kept as it is; otherwise it must
/// designate a 'consteval' function callable as a raw-token macro. Returns it
/// as a ConstantExpr, or null after a diagnostic.
static Expr *checkMacroImplementation(Sema &S, const FunctionDecl *Macro,
                                      unsigned Form, Expr *Impl) {
  if (Impl->containsErrors())
    return nullptr;
  if (Impl->isValueDependent() || Impl->isTypeDependent() ||
      Impl->isInstantiationDependent())
    return Impl;
  Expr::EvalResult R;
  const FunctionDecl *FD = nullptr;
  if (!Impl->getType()->isMetaInfoType()) {
    FD = namedImplementation(S, Impl);
    if (FD)
      R.Val = APValue(ReflectionValue::makeDeclaration(FD));
  } else if (Impl->EvaluateAsConstantExpr(R, S.Context)) {
    FD = reflectedFunction(R.Val);
  }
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
                                               Expr *Impl, bool AnyReceiver) {
  // Nothing else of the name of a macro declared without '!' in the
  // same scope, a macro with '!' (named X!) included. (The declaration is not
  // visible yet.)
  auto Conflict = [&](DeclarationName Name, bool OnlyPlain) {
    LookupResult Prev(SemaRef, Name, FD->getLocation(),
                      Sema::LookupOrdinaryName);
    Prev.suppressDiagnostics();
    SemaRef.LookupQualifiedName(Prev, FD->getDeclContext());
    for (NamedDecl *D : Prev) {
      // Declarations of one name declared without '!' overload each other.
      if (OnlyPlain != isPlainMacro(D))
        continue;
      Diag(FD->getLocation(), diag::err_ti_plain_macro_conflict)
          << (OnlyPlain ? Name : FD->getDeclName());
      Diag(D->getLocation(), diag::note_previous_declaration);
      FD->setInvalidDecl();
      return;
    }
  };
  if (isPlainForm(Form, FD->getDeclName())) {
    Conflict(FD->getDeclName(), /*OnlyPlain=*/false);
    if (!FD->isInvalidDecl())
      Conflict(getMacroIdentifier(FD->getIdentifier()), /*OnlyPlain=*/false);
    FD->getIdentifier()->setIsTIPlainMacro();
  } else if (IdentifierInfo *II = FD->getIdentifier();
             II && II->getName().ends_with("!")) {
    Conflict(&getASTContext().Idents.get(II->getName().drop_back()),
             /*OnlyPlain=*/true);
  }
  if (Form == TIMacroAttr::OperatorForm)
    noteOperatorMacro();
  noteMacros(macroKinds(FD, Form, AnyReceiver));
  Expr *Checked =
      Impl ? checkMacroImplementation(SemaRef, FD, Form, Impl) : nullptr;
  FD->addAttr(TIMacroAttr::CreateImplicit(getASTContext(), Checked, Form,
                                          AnyReceiver, FD->getLocation()));
}

unsigned SemaTokenInjection::macroKinds(const FunctionDecl *FD, unsigned Form,
                                        bool AnyReceiver) const {
  unsigned Kinds = 0;
  if (isPlainForm(Form, FD->getDeclName()))
    Kinds |= PlainMacros;
  if (Form == TIMacroAttr::ReceiverForm || AnyReceiver)
    Kinds |= ReceiverMacros;
  if (FD->getDeclContext()->getRedeclContext()->isRecord())
    Kinds |= MemberMacros;
  // A macro named X! whose X is a keyword.
  if (const IdentifierInfo *II = FD->getIdentifier();
      II && II->getName().ends_with("!") &&
      getASTContext()
          .Idents.get(II->getName().drop_back())
          .isTIKeywordMacroName())
    Kinds |= KeywordMacros;
  return Kinds;
}

void SemaTokenInjection::checkMacroRedeclaration(FunctionDecl *FD) {
  // Two declarations of the same name with the same parameters are an
  // error (an explicit specialization is no second declaration).
  const FunctionDecl *Prev = FD->getPreviousDecl();
  if (!Prev || FD->isFunctionTemplateSpecialization())
    return;
  // The same declaration of a header read again after an import whose global
  // module fragment has it (import gtl; then #include <meta>): one entity of
  // the global module, merged as other declarations are.
  if (Prev->isFromASTFile() && !Prev->isInNamedModule() &&
      !FD->isInNamedModule())
    return;
  Diag(FD->getLocation(), diag::err_ti_macro_redeclared) << FD->getDeclName();
  Diag(Prev->getLocation(), diag::note_previous_declaration);
  FD->setInvalidDecl();
}

void SemaTokenInjection::instantiateMacroAttr(
    const MultiLevelTemplateArgumentList &Args, const TIMacroAttr *A,
    Decl *New) {
  auto *FD = dyn_cast<FunctionDecl>(New);
  if (!FD || FD->hasAttr<TIMacroAttr>())
    return;
  if (A->getForm() == TIMacroAttr::OperatorForm)
    noteOperatorMacro();
  noteMacros(macroKinds(FD, A->getForm(), A->getAnyReceiver()));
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
                                          A->getAnyReceiver(), A->getRange()));
}

/// Whether the implementation of the macro \p FD depends on a template
/// parameter (a member of the class template that declares it): it is known
/// at an instantiation.
static bool implementationDepends(const FunctionDecl *FD) {
  const auto *A = FD->getAttr<TIMacroAttr>();
  const Expr *Impl = A ? A->getImpl() : nullptr;
  return Impl && !isa<ConstantExpr>(Impl) && Impl->isInstantiationDependent();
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
  // parser expands it. (Another use while it is built, such as
  // one in an instantiation it causes, is at another location.)
  if (OperatorMacroScope *Scope = InnermostOperatorMacro;
      Scope && !Scope->Selected && !Rewritten &&
      (Scope->OpLoc.isInvalid() || Loc == Scope->OpLoc) &&
      A->getMacroForm() == TIMacroAttr::OperatorForm) {
    Scope->Selected = const_cast<FunctionDecl *>(FD);
    return true;
  }
  // An expression that finds a macro declared without '!' is a
  // dependent name that finds it only at the instantiation, or the name of
  // the macro in an expansion of itself, where it is not a call.
  // A name whose declarations are all receiver forms is no call there.
  if (isPlainReceiverMacro(FD)) {
    Diag(Loc, diag::err_ti_macro_expr_other_form)
        << FD->getNameAsString() << /*without a receiver=*/0;
    return true;
  }
  if (isPlainMacro(FD)) {
    Diag(Loc, diag::err_ti_plain_macro_late)
        << FD << !SemaRef.inTemplateInstantiation();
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
  // An operator macro found by the lookup of a name is reflected only
  // through members_of (name! is declared as "name!"). A macro declared
  // without '!' is no call right after '^^': its name reflects the macro's
  // declaration, as members_of does.
  if (!llvm::any_of(Found, isExpressionMacro))
    return std::nullopt;
  if (llvm::all_of(Found, isPlainMacro) && !Found.isSingleResult())
    return std::nullopt;
  if (Found.isSingleResult())
    if (isPlainMacro(Found.getFoundDecl()))
      return CXXReflectExpr::Create(
          SemaRef.getASTContext(), CaretCaretLoc, Range,
          ReflectionValue::makeMacro(
              cast<FunctionDecl>(Found.getFoundDecl()->getUnderlyingDecl())));
  Diag(Found.getNameLoc(), diag::err_ti_macro_reflected)
      << Found.getLookupName() << Range;
  return ExprError();
}

void SemaTokenInjection::noteMacroOfName(Scope *Sc, CXXScopeSpec &SS,
                                         const DeclarationNameInfo &NameInfo) {
  IdentifierInfo *II = NameInfo.getName().getAsIdentifierInfo();
  if (!II)
    return;
  IdentifierInfo *MacroName = getMacroIdentifier(II);
  LookupResult R(SemaRef, DeclarationNameInfo(MacroName, NameInfo.getLoc()),
                 Sema::LookupOrdinaryName);
  R.suppressDiagnostics();
  if (SemaRef.LookupParsedName(R, Sc, &SS, /*ObjectType=*/QualType()) &&
      !R.empty())
    Diag((*R.begin())->getLocation(), diag::note_ti_macro_of_name)
        << MacroName;
}

namespace {
/// What a macro declaration has at an argument position.
enum class PositionKind { Typed, Dots, Absent };
} // namespace

/// What the macro declaration \p D has at argument position \p I (counted
/// from 0, after the receiver): a written type (a parameter, or a parameter
/// pack, which takes the rest), '...', or nothing.
static PositionKind positionKind(const NamedDecl *D, unsigned I) {
  const FunctionDecl *FD = D->getUnderlyingDecl()->getAsFunction();
  if (!FD)
    return PositionKind::Absent;
  unsigned NP = FD->getNumParams();
  const TIMacroAttr *A = macroAttr(D);
  unsigned Self = NP && A && A->getForm() == TIMacroAttr::ReceiverForm;
  bool PackLast = NP > Self && FD->getParamDecl(NP - 1)->isParameterPack();
  unsigned Pos = I + Self;
  if (Pos < NP || (PackLast && Pos >= NP - 1))
    return PositionKind::Typed;
  return FD->isVariadic() ? PositionKind::Dots : PositionKind::Absent;
}

/// Whether the macro declaration \p D takes \p N arguments (after the
/// receiver): its required ones, and no more than it has, unless it has '...'
/// or a parameter pack.
static bool takesArguments(const NamedDecl *D, unsigned N) {
  const FunctionDecl *FD = D->getUnderlyingDecl()->getAsFunction();
  if (!FD)
    return false;
  const TIMacroAttr *A = macroAttr(D);
  unsigned Self =
      FD->getNumParams() && A && A->getForm() == TIMacroAttr::ReceiverForm;
  unsigned Required = FD->getMinRequiredArguments();
  Required = Required > Self ? Required - Self : 0;
  if (N < Required)
    return false;
  return N + Self <= FD->getNumParams() || FD->isVariadic() ||
         (FD->getNumParams() > Self &&
          FD->getParamDecl(FD->getNumParams() - 1)->isParameterPack());
}

/// Whether the parameter of the macro declaration \p D at argument position
/// \p I (a written type) is an unconstrained placeholder: auto, auto&,
/// const auto&, auto&&, or such a pack.
static bool acceptsAnyType(const NamedDecl *D, unsigned I) {
  const FunctionDecl *FD = D->getUnderlyingDecl()->getAsFunction();
  const TIMacroAttr *A = macroAttr(D);
  unsigned NP = FD->getNumParams();
  unsigned Self = NP && A && A->getForm() == TIMacroAttr::ReceiverForm;
  const ParmVarDecl *P = FD->getParamDecl(std::min(I + Self, NP - 1));
  QualType T = P->getType();
  if (const auto *PE = T->getAs<PackExpansionType>())
    T = PE->getPattern();
  T = T.getNonReferenceType();
  const auto *TTP = T->getAs<TemplateTypeParmType>();
  const TemplateTypeParmDecl *Param = TTP ? TTP->getDecl() : nullptr;
  return Param && Param->isImplicit() && !Param->hasTypeConstraint();
}

/// How far the declarations \p Ds have written types (~0u: a parameter pack),
/// and the first position where one has '...' and another a written type, if
/// any (they may not be mixed).
static std::pair<unsigned, std::optional<unsigned>>
typedPositions(ArrayRef<const NamedDecl *> Ds) {
  unsigned Extent = 0;
  for (const NamedDecl *D : Ds) {
    const FunctionDecl *FD = D->getUnderlyingDecl()->getAsFunction();
    if (!FD)
      continue;
    unsigned I = 0;
    // Past the written parameters a position is '...' or nothing, or a pack.
    for (unsigned NP = FD->getNumParams() + 1; I <= NP; ++I)
      if (positionKind(D, I) != PositionKind::Typed)
        break;
    Extent = std::max(Extent, I > FD->getNumParams() ? ~0u : I);
  }
  std::optional<unsigned> Mixed;
  for (const NamedDecl *D : Ds) {
    const FunctionDecl *FD = D->getUnderlyingDecl()->getAsFunction();
    if (!FD || !FD->isVariadic())
      continue;
    // Its first '...' position: after its written parameters.
    unsigned First = 0;
    while (positionKind(D, First) == PositionKind::Typed)
      ++First;
    if (First < Extent && (!Mixed || First < *Mixed))
      Mixed = First;
  }
  return {Extent, Mixed};
}

/// Diagnoses the call of \p Name, whose argument position \p I is '...' in
/// \p Dots and a written type in \p Typed (null: \p I was analyzed because
/// ordinary lookup found nothing).
static void diagnoseMixedPosition(Sema &S, SourceLocation Loc,
                                  DeclarationName Name, unsigned I,
                                  const NamedDecl *Dots,
                                  const NamedDecl *Typed) {
  S.Diag(Loc, diag::err_ti_macro_mixed_position)
      << I + 1 << Name << (Typed ? 0 : 1);
  S.Diag(Dots->getLocation(), diag::note_ti_macro_position_dots) << I + 1;
  if (Typed)
    S.Diag(Typed->getLocation(), diag::note_ti_macro_position_typed) << I + 1;
}

/// The first argument of a receiver call: the expression written before '.'
/// or '->' ('->' is only spelling).
static Expr *receiverArgument(const SemaTokenInjection::MacroReceiver &R) {
  return R.Object;
}

/// As for a function ([basic.lookup.argdep]/3): a class member or
/// a block-scope declaration found by ordinary lookup turns off
/// argument-dependent lookup.
static bool turnsOffADL(const LookupResult &R) {
  return llvm::any_of(R, [](const NamedDecl *D) {
    const DeclContext *DC =
        D->getUnderlyingDecl()->getDeclContext()->getRedeclContext();
    return isa<UsingShadowDecl>(D) ? false
                                   : DC->isRecord() || DC->isFunctionOrMethod();
  });
}

/// The declarations of the call form \p Want among \p R and, with \p ADL,
/// those argument-dependent lookup finds into \p F; \p OtherForm: one of the
/// other form was found.
static void gatherMacroCandidates(Sema &S, LookupResult &R, bool ADL,
                                  bool Receiver,
                                  const SmallVectorImpl<Expr *> *ADLArgs,
                                  ArrayRef<Expr *> CallArgs, unsigned Want,
                                  LookupResult &F, bool &OtherForm) {
  // Lookup of a name without '!' also finds what is no macro.
  bool OnlyMacros = !isBangName(R.getLookupName());
  auto Consider = [&](NamedDecl *D) {
    const TIMacroAttr *A = macroAttr(D);
    if (!A && OnlyMacros)
      return;
    if (A && A->getForm() != Want) {
      OtherForm = true;
      return;
    }
    F.addDecl(D);
  };
  for (NamedDecl *D : R)
    Consider(D);
  if (ADL && !turnsOffADL(R)) {
    // Through the receiver alone (the namespaces of its type, the friends of
    // its class). At the definition, a receiver that depends on a template
    // parameter brings none (\p ADLArgs leaves it out); in template code read
    // at an instantiation, the actual type brings its own.
    ADLResult Found;
    S.ArgumentDependentLookup(R.getLookupName(), R.getNameLoc(),
                              ADLArgs ? ArrayRef<Expr *>(*ADLArgs)
                                      : CallArgs.take_front(Receiver ? 1 : 0),
                              Found);
    for (NamedDecl *D : Found)
      Consider(D);
  }
  F.resolveKind();
}

/// Whether no declaration of \p F has '...' at one of the first \p Analyzed
/// positions (the found ones have a type there, or argument-dependent lookup
/// needed it); an error otherwise, with \p Diagnose.
static bool checkAnalyzedPositions(Sema &S, const LookupResult &F,
                                   unsigned Analyzed, bool Diagnose) {
  for (unsigned I = 0; I != Analyzed; ++I) {
    const NamedDecl *Dots = nullptr, *Typed = nullptr;
    for (const NamedDecl *D : F) {
      PositionKind K = positionKind(D, I);
      if (K == PositionKind::Dots && !Dots)
        Dots = D;
      if (K == PositionKind::Typed && !Typed)
        Typed = D;
    }
    if (Dots) {
      if (Diagnose)
        diagnoseMixedPosition(S, F.getNameLoc(), F.getLookupName(), I, Dots,
                              Typed);
      return false;
    }
  }
  return true;
}

/// Whether the choice among \p F depends on a template parameter: a
/// dependent argument (\p DependentArgs; the receiver, \p ReceiverDepends,
/// is the argument in position 0 for a candidate with a 'this' parameter)
/// meets, in some candidate, a written type ('auto' in any form included),
/// or there is no candidate. Only '...' takes it as plain tokens.
static bool choiceDepends(Sema &S, const LookupResult &F,
                          ArrayRef<bool> DependentArgs, bool ReceiverDepends) {
  // Without -fexperimental-macro-support the macros are those found at the
  // definition, also for a dependent receiver; with none, the choice does
  // not wait: the caller's selection says there is no macro.
  if (F.empty())
    return S.getLangOpts().ExperimentalMacroSupport;
  bool Depends = llvm::any_of(F, [&](const NamedDecl *D) {
    const FunctionDecl *FD = D->getUnderlyingDecl()->getAsFunction();
    if (!FD)
      return false;
    const TIMacroAttr *A = macroAttr(D);
    if (ReceiverDepends && FD->getNumParams() && A &&
        A->getForm() == TIMacroAttr::ReceiverForm)
      return true;
    for (unsigned I = 0, N = DependentArgs.size(); I != N; ++I)
      if (DependentArgs[I] && positionKind(D, I) == PositionKind::Typed)
        return true;
    return false;
  });
  if (!Depends || ReceiverDepends)
    return Depends;
  // A dependent argument at a position whose type is an unconstrained
  // placeholder (auto, const auto&, ...) in the only declaration found that
  // reaches it and takes the call's number of arguments accepts any type:
  // nothing about its type decides, so the call is chosen now (the argument
  // stands as plain tokens, as at '...'). The same in both modes: the call
  // is in a part read at the definition (with the option, a declaration
  // part), where nothing waits.
  for (unsigned I = 0, N = DependentArgs.size(); I != N; ++I) {
    if (!DependentArgs[I])
      continue;
    const NamedDecl *Reaches = nullptr;
    unsigned Count = 0;
    for (const NamedDecl *D : F)
      if (positionKind(D, I) != PositionKind::Absent && takesArguments(D, N)) {
        Reaches = D;
        ++Count;
      }
    if (Count != 1 || !(positionKind(Reaches, I) == PositionKind::Dots ||
                        acceptsAnyType(Reaches, I)))
      return true;
  }
  return false;
}

/// Overload resolution of the call with \p CallArgs among \p F; the macro,
/// or null after a diagnostic (or, with \p NoneAccepts, when none is viable).
static FunctionDecl *resolveMacroOverload(
    Sema &S, LookupResult &F, const TemplateArgumentListInfo *TemplateArgs,
    bool Receiver, ArrayRef<Expr *> CallArgs, bool *NoneAccepts) {
  SourceLocation Loc = F.getNameLoc();
  DeclarationName Name = F.getLookupName();
  OverloadCandidateSet CS(Loc, OverloadCandidateSet::CSK_Normal);
  // (The overload machinery takes the arguments as modifiable.)
  TemplateArgumentListInfo Explicit;
  if (TemplateArgs)
    Explicit = *TemplateArgs;
  S.AddOverloadedCallCandidates(F, TemplateArgs ? &Explicit : nullptr,
                                CallArgs, CS);
  // A receiver declared 'this ...' is not ranked. As for the object of a
  // static member function ([over.match.best]/1), its conversion is neither
  // better nor worse than any other. (A function template's candidate is
  // deduced first: Clang defers the deduction otherwise.)
  if (Receiver) {
    CS.InjectNonDeducedTemplateCandidates(S);
    for (OverloadCandidate &C : CS)
      if (const TIMacroAttr *A = macroAttr(C.FoundDecl.getDecl());
          A && A->getAnyReceiver())
        C.IgnoreObjectArgument = true;
  }
  OverloadCandidateSet::iterator Best;
  switch (CS.BestViableFunction(S, Loc, Best)) {
  case OR_Success:
  // A deleted declaration is chosen like any other; the call that chose it
  // is diagnosed (expandSelectedMacro).
  case OR_Deleted:
    return Best->Function;
  case OR_Ambiguous:
    CS.NoteCandidates(
        PartialDiagnosticAt(Loc,
                            S.PDiag(diag::err_ti_macro_expr_ambiguous) << Name),
        S, OCD_AmbiguousCandidates, CallArgs);
    return nullptr;
  case OR_No_Viable_Function:
    if (NoneAccepts) {
      *NoneAccepts = true;
      return nullptr;
    }
    CS.NoteCandidates(
        PartialDiagnosticAt(Loc,
                            S.PDiag(diag::err_ti_macro_expr_no_match) << Name),
        S, OCD_AllCandidates, CallArgs);
    return nullptr;
  }
  llvm_unreachable("unknown overload result");
}

/// Selects the macro declaration \p Name ("name!") called with \p Args
/// (after the object of \p Recv) among the declarations \p R found and, if
/// \p ADL, those argument-dependent lookup finds, with the explicit template
/// arguments \p TemplateArgs if not null: overload resolution, a declaration
/// being a candidate only for its own call form. Returns the selected
/// declaration, or null after a diagnostic. With \p ChoiceDepends, only
/// whether the choice depends on a template parameter is decided.
static FunctionDecl *
selectMacro(Sema &S, Scope *Sc, LookupResult &R, bool ADL,
            const TemplateArgumentListInfo *TemplateArgs,
            const SemaTokenInjection::MacroReceiver *Recv,
            ArrayRef<Expr *> Args, bool *NoneAccepts = nullptr,
            const SmallVectorImpl<Expr *> *ADLArgs = nullptr,
            ArrayRef<bool> DependentArgs = {}, bool ReceiverDepends = false,
            bool *ChoiceDepends = nullptr, unsigned Analyzed = 0) {
  SmallVector<Expr *, 8> CallArgs;
  if (Recv) {
    Expr *Obj = receiverArgument(*Recv);
    if (!Obj)
      return nullptr;
    CallArgs.push_back(Obj);
  }
  CallArgs.append(Args.begin(), Args.end());
  unsigned Want = callForm(R, Recv);
  LookupResult F(S, R.getLookupNameInfo(), Sema::LookupOrdinaryName);
  F.suppressDiagnostics();
  bool OtherForm = false;
  gatherMacroCandidates(S, R, ADL, Recv, ADLArgs, CallArgs, Want, F, OtherForm);
  if (!checkAnalyzedPositions(S, F, Analyzed, /*Diagnose=*/!ChoiceDepends))
    return nullptr;
  if (ChoiceDepends) {
    *ChoiceDepends = choiceDepends(S, F, DependentArgs, ReceiverDepends);
    return nullptr;
  }
  if (F.empty() && NoneAccepts) {
    *NoneAccepts = true;
    return nullptr;
  }
  if (F.empty()) {
    if (OtherForm)
      S.Diag(R.getNameLoc(), diag::err_ti_macro_expr_other_form)
          << R.getLookupName().getAsString()
          << (Want == TIMacroAttr::ReceiverForm ? 1 : 0);
    else
      S.Diag(R.getNameLoc(), diag::err_ti_macro_undeclared)
          << R.getLookupName();
    return nullptr;
  }
  return resolveMacroOverload(S, F, TemplateArgs, Recv, CallArgs, NoneAccepts);
}

bool SemaTokenInjection::canBeMacroTemplateName(Scope *Sc,
                                                IdentifierInfo *Name,
                                                SourceLocation NameLoc) {
  LookupResult M(SemaRef, DeclarationNameInfo(getMacroIdentifier(Name), NameLoc),
                 Sema::LookupOrdinaryName);
  M.suppressDiagnostics();
  if (SemaRef.LookupName(M, Sc))
    return true;
  return mayNameTemplate(Sc, Name, NameLoc);
}

bool SemaTokenInjection::mayNameTemplate(Scope *Sc, IdentifierInfo *Name,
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
    Scope *Sc, CXXScopeSpec &SS, IdentifierInfo *Name,
    SourceLocation NameLoc) {
  Sema &S = SemaRef;
  if (SS.isInvalid())
    return MacroNameKind::None;
  LookupResult M(S, DeclarationNameInfo(getMacroIdentifier(Name), NameLoc),
                 Sema::LookupOrdinaryName);
  M.suppressDiagnostics();
  if (S.LookupParsedName(M, Sc, &SS, /*ObjectType=*/QualType()))
    return MacroNameKind::ExpressionMacro;
  // name!(args) also calls a macro declared without '!'.
  if (findPlainMacro(Sc, SS, Name, NameLoc))
    return MacroNameKind::ExpressionMacro;
  return MacroNameKind::None;
}

FunctionDecl *SemaTokenInjection::findPlainMacro(Scope *Sc, CXXScopeSpec &SS,
                                                 IdentifierInfo *Name,
                                                 SourceLocation NameLoc,
                                                 bool *Choose,
                                                 bool ReceiverOnly) {
  LookupResult R(SemaRef, DeclarationNameInfo(Name, NameLoc),
                 Sema::LookupOrdinaryName);
  if (!lookupPlainMacros(Sc, SS, Name, NameLoc, R) ||
      (!ReceiverOnly && llvm::all_of(R, isPlainReceiverMacro)))
    return nullptr;
  auto *FD = R.getRepresentativeDecl()->getUnderlyingDecl()->getAsFunction();
  if (Choose)
    *Choose = !(R.isSingleResult() && !FD->getPrimaryTemplate() &&
                !isa<FunctionTemplateDecl>(R.getFoundDecl()) &&
                FD->getNumParams() == 0 && FD->isVariadic());
  return FD;
}

/// \p Args between '(' at \p Open and ')' at \p Close, into \p Out.
static void bracketArguments(ArrayRef<Token> Args, SourceLocation Open,
                             SourceLocation Close,
                             SmallVectorImpl<Token> &Out) {
  auto Paren = [&](tok::TokenKind K, SourceLocation Loc) {
    Token T;
    T.startToken();
    T.setKind(K);
    T.setLocation(Loc);
    T.setLength(1);
    return T;
  };
  Out.push_back(Paren(tok::l_paren, Open));
  Out.append(Args.begin(), Args.end());
  Out.push_back(Paren(tok::r_paren, Close));
}

bool SemaTokenInjection::hasPlainReceiverMacros(Scope *Sc, IdentifierInfo *Name,
                                                SourceLocation NameLoc,
                                                Expr *Object) {
  LookupResult R(SemaRef, DeclarationNameInfo(Name, NameLoc),
                 Sema::LookupOrdinaryName);
  R.suppressDiagnostics();
  SemaRef.LookupName(R, Sc);
  if (llvm::any_of(R, isPlainReceiverMacro))
    return true;
  if (Object->isTypeDependent() || turnsOffADL(R))
    return false;
  ADLResult Through;
  SemaRef.ArgumentDependentLookup(Name, NameLoc, Object, Through);
  return llvm::any_of(Through, isPlainReceiverMacro);
}

static bool diagnoseDeletedMacro(Sema &S, const FunctionDecl *Macro,
                                 SourceLocation Loc);

/// Ordinary lookup into \p R of its name where the template that Sema's
/// context instantiates is defined: in the classes and namespaces around it,
/// innermost first, of what was declared before its definition.
static void lookUpWhereTemplateIsDefined(Sema &S, LookupResult &R,
                                         uint64_t Mark) {
  SemaTokenInjection::LookupMarkScope AtDefinition(S.TokenInjection(), Mark);
  for (DeclContext *DC = S.CurContext; DC; DC = DC->getParent()) {
    if (!DC->isFileContext() && !DC->isRecord())
      continue;
    LookupResult Here(S, R.getLookupNameInfo(), Sema::LookupOrdinaryName);
    Here.suppressDiagnostics();
    if (!S.LookupQualifiedName(Here, DC) || Here.isAmbiguous())
      continue;
    for (NamedDecl *D : Here)
      R.addDecl(D);
    R.resolveKind();
    return;
  }
}

uint64_t SemaTokenInjection::instantiatedDefinitionMark() const {
  if (hasActiveLookupMark())
    return ActiveLookupMark;
  for (const DeclContext *DC = SemaRef.CurContext; DC; DC = DC->getParent()) {
    const Decl *Of = nullptr;
    if (const auto *FD = dyn_cast<FunctionDecl>(DC))
      Of = FD->getTemplateInstantiationPattern(/*ForDefinition=*/false);
    else if (const auto *RD = dyn_cast<CXXRecordDecl>(DC))
      Of = RD->getTemplateInstantiationPattern();
    if (Of)
      return definitionMark(Of);
  }
  return 0;
}

/// The macros declared without '!' named \p Name that ordinary lookup finds
/// where the template being instantiated is defined, into \p R.
static void plainMacrosAtDefinition(Sema &S, uint64_t Mark, LookupResult &R) {
  lookUpWhereTemplateIsDefined(S, R, Mark);
  LookupResult::Filter Keep = R.makeFilter();
  while (Keep.hasNext())
    if (!isPlainMacro(Keep.next()))
      Keep.erase();
  Keep.done();
}

bool SemaTokenInjection::hasPlainReceiverMacrosAtInstantiation(
    Expr *Object, const DeclarationNameInfo &Name) {
  IdentifierInfo *II = Name.getName().getAsIdentifierInfo();
  if (!mayHaveMacros(PlainMacros) || !II || !II->isTIPlainMacro() ||
      Object->isTypeDependent())
    return false;
  LookupResult R(SemaRef, Name, Sema::LookupOrdinaryName);
  R.suppressDiagnostics();
  plainMacrosAtDefinition(SemaRef, instantiatedDefinitionMark(), R);
  if (llvm::any_of(R, isPlainReceiverMacro))
    return true;
  ADLResult Through;
  Expr *Args[] = {Object};
  SemaRef.ArgumentDependentLookup(Name.getName(), Name.getLoc(), Args, Through);
  return llvm::any_of(Through, isPlainReceiverMacro);
}

std::optional<ExprResult> SemaTokenInjection::substitutePlainReceiverCall(
    Expr *Object, bool IsArrow, const DeclarationNameInfo &Name,
    ArrayRef<Expr *> Args, bool Bracketless, SourceRange Site) {
  Sema &S = SemaRef;
  SourceLocation NameLoc = Name.getLoc();
  uint64_t Mark = instantiatedDefinitionMark();
  LookupResult R(S, Name, Sema::LookupOrdinaryName);
  R.suppressDiagnostics();
  plainMacrosAtDefinition(S, Mark, R);
  // The receiver and the arguments as element tokens, as an operator
  // macro's operands at an instantiation.
  SmallVector<Token, 1> ReceiverTokens;
  makeElementTokens(Object, NameLoc, ReceiverTokens);
  MacroReceiver Receiver;
  Receiver.Tokens = ReceiverTokens;
  Receiver.Object = Object;
  Receiver.IsArrow = IsArrow;
  Receiver.OrMember = true;
  bool NoneAccepts = false;
  FunctionDecl *Macro =
      selectMacro(S, /*Sc=*/nullptr, R, /*ADL=*/true, /*TemplateArgs=*/nullptr,
                  &Receiver, Args, &NoneAccepts);
  if (NoneAccepts)
    return std::nullopt;
  if (!Macro)
    return ExprResult(ExprError());
  Sema::NonSFINAEContext Reported(S);
  CalledMacros[NameLoc.getRawEncoding()] = Macro;
  if (diagnoseDeletedMacro(S, Macro, NameLoc))
    return ExprResult(ExprError());
  FunctionDecl *Impl = getMacroImplementation(Macro);
  if (!Impl)
    return ExprResult(ExprError());
  LookupResult ImplR(S, DeclarationNameInfo(Impl->getDeclName(), NameLoc),
                     Sema::LookupOrdinaryName);
  ImplR.addDecl(Impl);
  ImplR.resolveKind();
  SmallVector<Token, 8> ArgTokens, Bracketed;
  makeElementTokens(Args, NameLoc, ArgTokens);
  if (!Bracketless)
    bracketArguments(ArgTokens, NameLoc, Site.getEnd(), Bracketed);
  CXXScopeSpec NoSS;
  const ConstevalBlockDecl *Block = nullptr;
  const TokenSequence *Expansion =
      callMacro(/*Sc=*/nullptr, ImplR, NoSS, Macro->getDeclName(), NameLoc,
                /*TemplateArgs=*/nullptr, ReceiverTokens, IsArrow, Bracketed,
                Site, "macro:plain", &Block);
  if (!Expansion)
    return ExprResult(ExprError());
  // In the expansion the macro's own name is no call again.
  SmallVector<Token, 32> Toks(Expansion->tokens());
  for (Token &T : Toks)
    if (T.is(tok::identifier) &&
        T.getIdentifierInfo() == Name.getName().getAsIdentifierInfo())
      T.setFlag(Token::DisableExpand);
  sema::TokenInjectionHandler *H = requireTokenInjectionHandler(NameLoc);
  if (!H)
    return ExprResult(ExprError());
  InjectionSite At;
  At.Context = S.CurContext;
  At.Loc = NameLoc;
  At.LookupMark = Mark;
  return H->InjectExpressionAtInstantiation(
      TokenSequence::create(getASTContext(), Toks), Site, At);
}

bool SemaTokenInjection::lookupPlainMacros(Scope *Sc, CXXScopeSpec &SS,
                                           IdentifierInfo *Name,
                                           SourceLocation NameLoc,
                                           LookupResult &R) {
  Sema &S = SemaRef;
  if (!Sc || SS.isInvalid())
    return false;
  R.suppressDiagnostics();
  if (SS.isNotEmpty() && S.isDependentScopeSpecifier(SS) &&
      !S.computeDeclContext(SS, /*EnteringContext=*/false)) {
    // A dependent qualifier (T::X) is looked up with T known in a
    // part read at the instantiation; at the definition it finds nothing.
    CXXScopeSpec Known(SS);
    if (!substituteKnown(Known))
      return false;
    bool Found = false;
    withKnownArguments([&] {
      DeclContext *DC = S.computeDeclContext(Known);
      if (!DC || S.RequireCompleteDeclContext(Known, DC))
        return false;
      Found = S.LookupQualifiedName(R, DC);
      return true;
    });
    if (!Found)
      return false;
  } else if (!S.LookupParsedName(R, Sc, &SS, /*ObjectType=*/QualType())) {
    return false;
  }
  return !R.empty() && !R.isAmbiguous() && llvm::all_of(R, isPlainMacro);
}

/// A call at \p Loc chose the macro declaration \p Macro: whether it is
/// deleted, which is an error.
static bool diagnoseDeletedMacro(Sema &S, const FunctionDecl *Macro,
                                 SourceLocation Loc) {
  if (!Macro->isDeleted())
    return false;
  S.Diag(Loc, diag::err_ti_macro_deleted) << Macro;
  S.Diag(Macro->getLocation(), diag::note_availability_specified_here)
      << Macro << /*deleted=*/1;
  return true;
}

const TokenSequence *SemaTokenInjection::expandPlainMacro(
    Scope *Sc, FunctionDecl *Macro, SourceLocation NameLoc,
    ArrayRef<Token> Args, SourceRange Site, const ConstevalBlockDecl **Block) {
  Sema &S = SemaRef;
  // As for every macro call (ActOnMacroCall): its errors are reported.
  Sema::NonSFINAEContext Reported(S);
  CalledMacros[NameLoc.getRawEncoding()] = Macro;
  if (diagnoseDeletedMacro(S, Macro, NameLoc))
    return nullptr;
  FunctionDecl *Impl = getMacroImplementation(Macro);
  // An erroneous implementation has been diagnosed at the declaration.
  if (!Impl)
    return nullptr;
  LookupResult ImplR(S, DeclarationNameInfo(Impl->getDeclName(), NameLoc),
                     Sema::LookupOrdinaryName);
  ImplR.addDecl(Impl);
  ImplR.resolveKind();
  CXXScopeSpec NoSS;
  return callMacro(Sc, ImplR, NoSS, Macro->getDeclName(), NameLoc,
                   /*TemplateArgs=*/nullptr, /*ReceiverTokens=*/{},
                   /*IsArrow=*/false, Args, Site, "macro:plain", Block);
}

IdentifierInfo *SemaTokenInjection::getMacroIdentifier(IdentifierInfo *Name) {
  return &getASTContext().Idents.get((Name->getName() + "!").str());
}

/// A member macro is named like a static member function: access control
/// applies to the declaration that \p R found for \p Macro.
static void checkMacroAccess(Sema &S, LookupResult &R, FunctionDecl *Macro,
                             SourceLocation Loc) {
  CXXRecordDecl *NamingClass = R.getNamingClass();
  if (!NamingClass || !S.getLangOpts().AccessControl)
    return;
  const Decl *Want = Macro->getPrimaryTemplate()
                         ? static_cast<const Decl *>(Macro->getPrimaryTemplate())
                         : Macro;
  for (auto I = R.begin(), E = R.end(); I != E; ++I)
    if ((*I)->getUnderlyingDecl()->getCanonicalDecl() ==
        Want->getCanonicalDecl()) {
      // The macro chosen, as a member named in an expression (CheckMemberAccess
      // is the silent check of typo correction).
      LookupResult One(S, DeclarationNameInfo(R.getLookupName(), Loc),
                       R.getLookupKind());
      One.setNamingClass(NamingClass);
      One.addDecl(I.getDecl(), I.getAccess());
      One.resolveKind();
      S.CheckLookupAccess(One);
      One.suppressDiagnostics();
      return;
    }
}

void SemaTokenInjection::lookupMacroInSpecialization(LookupResult &R, Scope *Sc,
                                                     CXXScopeSpec &SS,
                                                     SourceLocation NameLoc) {
  Sema &S = SemaRef;
  auto InSpecialization = [&](DeclContext *DC) {
    auto *RD = dyn_cast_or_null<CXXRecordDecl>(DC);
    if (!RD || !RD->isDependentContext())
      return false;
    CXXRecordDecl *Spec = nullptr;
    withKnownArguments([&] {
      QualType T =
          S.SubstType(S.Context.getCanonicalTagType(RD),
                      *InnermostTemplateCode->Args, NameLoc, DeclarationName());
      Spec = T.isNull() || T->isDependentType() ? nullptr
                                                : T->getAsCXXRecordDecl();
      return Spec != nullptr;
    });
    if (!Spec || !Spec->isCompleteDefinition())
      return false;
    S.LookupQualifiedName(R, Spec);
    return !R.empty();
  };
  if (SS.isNotEmpty()) {
    InSpecialization(S.computeDeclContext(SS, /*EnteringContext=*/false));
    return;
  }
  for (Scope *X = Sc; X && R.empty(); X = X->getParent())
    if (auto *DC = X->getEntity(); DC && DC->isRecord())
      InSpecialization(DC);
}

SemaTokenInjection::MacroExpansion SemaTokenInjection::expandPlainMacroCall(
    Scope *Sc, FunctionDecl *Plain, SourceLocation NameLoc,
    ArrayRef<Token> Args, bool Bracketless, SourceRange Site) {
  // name!(args) of a macro declared without '!' passes '( args )'.
  SmallVector<Token, 16> Bracketed;
  if (!Bracketless)
    bracketArguments(Args, NameLoc, Site.getEnd(), Bracketed);
  const ConstevalBlockDecl *Block = nullptr;
  MacroExpansion Result{
      expandPlainMacro(Sc, Plain, NameLoc, Bracketed, Site, &Block)};
  Result.Block = Block;
  Result.Plain = true;
  return Result;
}

/// The macro declarations of the call's form (\p Receiver: the receiver
/// form) among \p R into \p Found, and, with \p UseADL, those that
/// argument-dependent lookup finds through the receiver; \p Limit and
/// \p Mixed: the positions whose arguments are analyzed (typedPositions).
static void macroCandidates(Sema &S, LookupResult &R,
                            const SemaTokenInjection::MacroReceiver *Receiver,
                            bool UseADL, bool UnknownReceiver,
                            SourceLocation NameLoc,
                            SmallVectorImpl<const NamedDecl *> &Found,
                            unsigned &Limit, std::optional<unsigned> &Mixed) {
  unsigned Want = callForm(R, Receiver);
  // Lookup of a name without '!' also finds what is no macro.
  bool OnlyMacros = !isBangName(R.getLookupName());
  auto Candidate = [&](const NamedDecl *D) {
    const TIMacroAttr *A = macroAttr(D);
    return A ? A->getForm() == Want : !OnlyMacros;
  };
  for (const NamedDecl *D : R)
    if (Candidate(D))
      Found.push_back(D);
  auto Positions = [&] {
    std::tie(Limit, Mixed) = typedPositions(Found);
    if (Mixed)
      Limit = std::min(Limit, *Mixed);
  };
  if (!Found.empty())
    Positions();
  // Argument-dependent lookup only for the receiver form (and operators);
  // name!(...) uses ordinary lookup alone. The receiver is read before the
  // call: the candidates found through it are known now, and their typed
  // positions are analyzed as those of the others.
  if (!UseADL || UnknownReceiver || turnsOffADL(R))
    return;
  ADLResult Through;
  S.ArgumentDependentLookup(R.getLookupName(), NameLoc, Receiver->Object,
                            Through);
  size_t Ordinary = Found.size();
  for (NamedDecl *D : Through)
    if (Candidate(D) &&
        !llvm::is_contained(ArrayRef(Found).take_front(Ordinary), D))
      Found.push_back(D);
  if (Found.size() != Ordinary)
    Positions();
}

/// The call of \p MacroName reaches the position \p Mixed, where one of
/// \p Found has '...' and another a written type: ill-formed.
static void diagnoseMixedCall(Sema &S, SourceLocation NameLoc,
                              IdentifierInfo *MacroName, unsigned Mixed,
                              ArrayRef<const NamedDecl *> Found) {
  const NamedDecl *Dots = nullptr, *Typed = nullptr;
  for (const NamedDecl *D : Found) {
    PositionKind K = positionKind(D, Mixed);
    if (K == PositionKind::Dots && !Dots)
      Dots = D;
    if (K == PositionKind::Typed && !Typed)
      Typed = D;
  }
  diagnoseMixedPosition(S, NameLoc, MacroName, Mixed, Dots, Typed);
}

/// The implementation of \p Macro depends on a template parameter and the
/// call is read once, where the template is defined (without
/// -fexperimental-macro-support): an error.
static void diagnoseDependentImplementation(Sema &S, FunctionDecl *Macro,
                                            SourceLocation NameLoc) {
  Expr *Named = Macro->getAttr<TIMacroAttr>()->getImpl();
  const FunctionDecl *ImplFD = namedImplementation(S, Named);
  std::string What =
      ImplFD ? ImplFD->getQualifiedNameAsString()
             : Lexer::getSourceText(
                   CharSourceRange::getTokenRange(Named->getSourceRange()),
                   S.getSourceManager(), S.getLangOpts())
                   .str();
  if (ImplFD)
    if (const auto *RD = dyn_cast<CXXRecordDecl>(ImplFD->getDeclContext());
        RD && RD->getDescribedClassTemplate()) {
      // Box<T>::m_impl: the template with its parameters.
      What = QualType(S.Context.getCanonicalTagType(RD))
                 .getAsString(S.getPrintingPolicy()) +
             "::" + ImplFD->getNameAsString();
    }
  S.Diag(NameLoc, diag::err_ti_macro_impl_dependent)
      << Macro << ("'" + What + "'");
  S.Diag(ImplFD ? ImplFD->getLocation() : Named->getExprLoc(),
         diag::note_ti_macro_impl)
      << Macro;
}

bool SemaTokenInjection::resolveDependentArguments(
    Scope *Sc, LookupResult &R, bool UseADL,
    const TemplateArgumentListInfo *TemplateArgs,
    const MacroReceiver *&Receiver, MacroReceiver &KnownReceiver,
    bool UnknownReceiver, const SmallVectorImpl<Expr *> &ADLArgs,
    unsigned Analyzed, SmallVectorImpl<Expr *> &ArgExprs, bool &PackArgs) {
  Sema &S = SemaRef;
  SmallVector<Expr *, 4> Known;
  if (!UnknownReceiver &&
      substituteKnown(ArgExprs, Known, /*Evaluated=*/PackArgs)) {
    ArgExprs.assign(Known.begin(), Known.end());
    return true;
  }
  if (isParsingTemplateCode())
    return false;
  // In a part read at the definition. If the choice depends on a template
  // parameter (a dependent argument meets a parameter that takes its type
  // into account, or nothing is found), the call is ill-formed
  // (waitingCall). Otherwise the call is expanded here: a dependent
  // argument or receiver is plain tokens, which only a parameter that
  // accepts any type takes (an lvalue of int stands for it).
  SmallVector<bool, 4> DependentArgs;
  for (const Expr *E : ArgExprs)
    DependentArgs.push_back(E->isTypeDependent());
  bool ChoiceDepends = false;
  if (UnknownReceiver || llvm::is_contained(DependentArgs, true))
    selectMacro(S, Sc, R, UseADL, TemplateArgs, Receiver, ArgExprs,
                /*NoneAccepts=*/nullptr, &ADLArgs, DependentArgs,
                UnknownReceiver, &ChoiceDepends, Analyzed);
  if (ChoiceDepends)
    return false;
  ASTContext &Ctx = S.Context;
  for (Expr *&E : ArgExprs)
    if (E->isTypeDependent())
      E = new (Ctx) OpaqueValueExpr(E->getBeginLoc(), Ctx.IntTy, VK_LValue);
  if (UnknownReceiver) {
    KnownReceiver.Object = new (Ctx)
        OpaqueValueExpr(Receiver->Object->getBeginLoc(), Ctx.IntTy, VK_LValue);
    Receiver = &KnownReceiver;
  }
  // The macro gets the arguments as written, packs included.
  PackArgs = false;
  return true;
}

void SemaTokenInjection::knownMacroReceiver(const MacroReceiver *&Receiver,
                                            MacroReceiver &Known, bool &Unknown,
                                            SmallVectorImpl<Expr *> &ADLArgs) {
  if (!Receiver)
    return;
  // What argument-dependent lookup goes through at the definition: the
  // receiver and the arguments that do not depend on a template parameter
  // as written.
  if (!Receiver->Object->isTypeDependent()) {
    ADLArgs.push_back(Receiver->Object);
    return;
  }
  Known = *Receiver;
  Known.Object = knownReceiver(Receiver->Object);
  if (Known.Object)
    Receiver = &Known;
  else
    Unknown = true;
}

bool SemaTokenInjection::knownTemplateArguments(
    const TemplateArgumentListInfo *&TemplateArgs,
    TemplateArgumentListInfo &Known) {
  if (!TemplateArgs ||
      llvm::none_of(TemplateArgs->arguments(),
                    [](const TemplateArgumentLoc &A) {
                      return A.getArgument().isInstantiationDependent();
                    }))
    return true;
  if (!substituteKnown(*TemplateArgs, Known))
    return false;
  TemplateArgs = &Known;
  return true;
}

/// The arguments of the macro call \p MacroName at \p Site, given to
/// \p ParseArguments. Those at the positions where the declarations found
/// have a written type are analyzed where they are written (\p Analyzed of
/// them), the others are not looked at; where one has '...' and another a
/// type, the call is ill-formed. With nothing found (a receiver call), every
/// argument is analyzed (for argument-dependent lookup); with '...'
/// everywhere, nothing is, and argument-dependent lookup adds nothing. False
/// after a diagnostic.
static bool parseMacroArguments(
    Sema &S, LookupResult &R, const SemaTokenInjection::MacroReceiver *Receiver,
    bool UseADL, bool UnknownReceiver, IdentifierInfo *MacroName,
    SourceLocation NameLoc, SourceRange Site,
    SemaTokenInjection::MacroArgumentParser ParseArguments,
    SmallVectorImpl<Expr *> &ArgExprs, SmallVectorImpl<Token> &ImplArgs,
    unsigned &Analyzed) {
  SmallVector<const NamedDecl *, 4> Found;
  unsigned Limit = ~0u;
  std::optional<unsigned> Mixed;
  macroCandidates(S, R, Receiver, UseADL, UnknownReceiver, NameLoc, Found,
                  Limit, Mixed);
  bool More = false;
  if (!ParseArguments(Limit, ArgExprs, More, ImplArgs))
    return false;
  if (Mixed && ArgExprs.size() == *Mixed && More) {
    diagnoseMixedCall(S, NameLoc, MacroName, *Mixed, Found);
    return false;
  }
  Analyzed = ArgExprs.size();
  // The positions after them, not looked at: one argument stands for them,
  // so that a declaration that does not reach them does not accept the call.
  if (More)
    ArgExprs.push_back(new (S.Context) OpaqueValueExpr(
        Site.getEnd(), S.Context.VoidTy, VK_PRValue));
  return true;
}

bool SemaTokenInjection::lookupMacroName(Scope *Sc, CXXScopeSpec &SS,
                                         LookupResult &R,
                                         IdentifierInfo *MacroName,
                                         SourceLocation NameLoc) {
  Sema &S = SemaRef;
  // A macro name that depends on a template parameter (P::name! with a
  // dependent P that is not the current instantiation) cannot be found where
  // the template is defined.
  if (SS.isNotEmpty() && S.isDependentScopeSpecifier(SS) &&
      !S.computeDeclContext(SS, /*EnteringContext=*/false) &&
      !substituteKnown(SS)) {
    Diag(NameLoc, diag::err_ti_macro_name_dependent)
        << MacroName << SS.getRange();
    return false;
  }
  if (!S.LookupParsedName(R, Sc, &SS, /*ObjectType=*/QualType()) &&
      R.isAmbiguous())
    return false;
  // A macro that a member's decorator declares in a class template
  // (@std::meta::macro on a static member function) is declared in each
  // specialization, not in the template. In template code read with the
  // arguments known, a name the template's class does not have is looked up
  // in the specialization, the qualifier's or, unqualified, that of each
  // enclosing class.
  if (R.empty() && isParsingTemplateCode())
    lookupMacroInSpecialization(R, Sc, SS, NameLoc);
  return true;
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
  // Lookup of name! finds macro declarations only; they are declared with
  // the identifier "name!", which no other lookup names.
  IdentifierInfo *MacroName = getMacroIdentifier(Name);
  LookupResult R(S, DeclarationNameInfo(MacroName, NameLoc),
                 Sema::LookupOrdinaryName);
  R.suppressDiagnostics();
  // In template code parsed at an instantiation, what depends on a template
  // parameter is decided with the known arguments where they decide it
  // (substituteKnown); the rest waits.
  MacroReceiver KnownReceiver;
  bool UnknownReceiver = false;
  SmallVector<Expr *, 4> ADLArgs;
  knownMacroReceiver(Receiver, KnownReceiver, UnknownReceiver, ADLArgs);
  // Template arguments written after the name (name<T>!) that depend on a
  // template parameter and are not known yet: the macro cannot be chosen and
  // run now, the call waits (once its name is found and its arguments are
  // parsed, as a call whose arguments depend on one).
  TemplateArgumentListInfo KnownTemplateArgs;
  bool UnknownTemplateArgs =
      !knownTemplateArguments(TemplateArgs, KnownTemplateArgs);
  // obj.name(...): the macros declared without '!' of the name.
  bool OrMember = Receiver && Receiver->OrMember;
  if (OrMember) {
    MacroName = Name;
    R.setLookupName(Name);
    if (!S.LookupParsedName(R, Sc, &SS, /*ObjectType=*/QualType()) &&
        R.isAmbiguous())
      return {};
    LookupResult::Filter Keep = R.makeFilter();
    while (Keep.hasNext())
      if (!isPlainMacro(Keep.next()))
        Keep.erase();
    Keep.done();
  } else if (!lookupMacroName(Sc, SS, R, MacroName, NameLoc)) {
    return {};
  }
  // name!(args), or a call without '!', of macros declared without '!':
  // one that takes '(...)' takes it; among others the arguments choose.
  bool PlainCall = OrMember;
  if (R.empty() && !Receiver && !TemplateArgs) {
    bool Choose = false;
    FunctionDecl *Plain = findPlainMacro(Sc, SS, Name, NameLoc, &Choose,
                                         /*ReceiverOnly=*/true);
    if (Plain && !Choose)
      return expandPlainMacroCall(Sc, Plain, NameLoc, Args, Bracketless, Site);
    if (Plain) {
      R.setLookupName(Name);
      lookupPlainMacros(Sc, SS, Name, NameLoc, R);
      MacroName = Name;
      PlainCall = true;
    }
  }
  // Only a receiver call may still be found by argument-dependent lookup.
  if (R.empty() && (SS.isNotEmpty() || !Receiver)) {
    Diag(NameLoc, diag::err_ti_macro_undeclared) << MacroName;
    return {};
  }
  bool UseADL = SS.isEmpty() && Receiver;
  SmallVector<Expr *, 4> ArgExprs;
  SmallVector<Token, 16> ImplArgs;
  unsigned Analyzed = 0;
  if (!parseMacroArguments(S, R, Receiver, UseADL, UnknownReceiver, MacroName,
                           NameLoc, Site, ParseArguments, ArgExprs, ImplArgs,
                           Analyzed))
    return {};
  Args = ImplArgs;
  if (UnknownTemplateArgs)
    return MacroExpansion::dependent(/*IsExpression=*/true);
  // Pack arguments: in template code parsed at an instantiation, the macro
  // receives one element token per substituted argument, pack or not,
  // instead of the tokens as written; elsewhere the call waits.
  bool PackArgs = llvm::any_of(
      ArgExprs, [](const Expr *E) { return isa<PackExpansionExpr>(E); });
  auto Depends = [](const Expr *E) {
    return E->isTypeDependent() || E->isValueDependent() ||
           E->isInstantiationDependent();
  };
  if ((UnknownReceiver || llvm::any_of(ArgExprs, Depends)) &&
      !resolveDependentArguments(Sc, R, UseADL, TemplateArgs, Receiver,
                                 KnownReceiver, UnknownReceiver, ADLArgs,
                                 Analyzed, ArgExprs, PackArgs))
    return MacroExpansion::dependent(/*IsExpression=*/true);
  // In template code parsed at an instantiation, ordinary lookup finds what
  // was visible where the template is defined (the active lookup mark),
  // argument-dependent lookup what the actual types bring.
  bool NoneAccepts = false;
  FunctionDecl *Macro =
      selectMacro(S, Sc, R, UseADL, TemplateArgs, Receiver, ArgExprs,
                  OrMember ? &NoneAccepts : nullptr, /*ADLArgs=*/nullptr,
                  /*DependentArgs=*/{}, /*ReceiverDepends=*/false,
                  /*ChoiceDepends=*/nullptr, Analyzed);
  if (NoneAccepts) {
    MacroExpansion Member;
    Member.NoneAccepted = true;
    return Member;
  }
  if (!Macro)
    return {};
  if (!PlainCall)
    return expandSelectedMacro(Sc, R, Macro, MacroName, NameLoc, Receiver,
                               ArgExprs, PackArgs, Args, Site);
  // A macro declared without '!' receives the bracketed group, the brackets
  // included, or nothing for a call without one (spec 3.10).
  SmallVector<Token, 16> Bracketed;
  if (!Bracketless)
    bracketArguments(Args, NameLoc, Site.getEnd(), Bracketed);
  MacroExpansion Result =
      expandSelectedMacro(Sc, R, Macro, MacroName, NameLoc, Receiver, ArgExprs,
                          /*PackArgs=*/false, Bracketed, Site);
  Result.Plain = true;
  return Result;
}

SemaTokenInjection::MacroExpansion SemaTokenInjection::expandSelectedMacro(
    Scope *Sc, LookupResult &R, FunctionDecl *Macro, IdentifierInfo *MacroName,
    SourceLocation NameLoc, const MacroReceiver *Receiver,
    ArrayRef<Expr *> ArgExprs, bool PackArgs, ArrayRef<Token> Args,
    SourceRange Site) {
  Sema &S = SemaRef;
  checkMacroAccess(S, R, Macro, NameLoc);
  if (diagnoseDeletedMacro(S, Macro, NameLoc))
    return {};
  // A macro of a class template whose implementation depends on a template
  // parameter (= m_impl, a member of it): known in the specialization, where
  // the call is expanded. In template code parsed at an instantiation, the
  // macro of the specialization (lookup found the template's).
  if (implementationDepends(Macro) && isParsingTemplateCode()) {
    withKnownArguments([&] {
      if (auto *Inst = dyn_cast_or_null<FunctionDecl>(SemaRef.FindInstantiatedDecl(
              NameLoc, Macro, *InnermostTemplateCode->Args)))
        Macro = Inst;
      return true;
    });
  }
  CalledMacros[NameLoc.getRawEncoding()] = Macro;
  FunctionDecl *Impl = getMacroImplementation(Macro);
  if (!Impl && implementationDepends(Macro)) {
    // Without -fexperimental-macro-support the call is read once, where the
    // template is defined; the macro depends on a template parameter, as a
    // dependent macro name does.
    if (!S.getLangOpts().ExperimentalMacroSupport) {
      diagnoseDependentImplementation(S, Macro, NameLoc);
      return {};
    }
    return MacroExpansion::dependent(/*IsExpression=*/true);
  }
  // An erroneous implementation has been diagnosed at the declaration.
  if (!Impl)
    return {};
  LookupResult ImplR(S, DeclarationNameInfo(Impl->getDeclName(), NameLoc),
                     Sema::LookupOrdinaryName);
  ImplR.addDecl(Impl);
  ImplR.resolveKind();
  SmallVector<Token, 8> ElementArgs;
  if (PackArgs) {
    makeElementTokens(ArgExprs, NameLoc, ElementArgs);
    Args = ElementArgs;
  }
  CXXScopeSpec NoSS;
  const ConstevalBlockDecl *Block = nullptr;
  const TokenSequence *Expansion = callMacro(
      Sc, ImplR, NoSS, MacroName, NameLoc, /*TemplateArgs=*/nullptr,
      Receiver ? Receiver->Tokens : ArrayRef<Token>(),
      Receiver && Receiver->IsArrow, Args, Site,
      Receiver ? "macro:receiver" : "macro:raw", &Block);
  MacroExpansion Result{Expansion};
  Result.Block = Block;
  return Result;
}

const TokenSequence *SemaTokenInjection::callMacro(
    Scope *Sc, LookupResult &R, CXXScopeSpec &CallSS, DeclarationName Name,
    SourceLocation NameLoc, const TemplateArgumentListInfo *TemplateArgs,
    ArrayRef<Token> ReceiverTokens, bool IsArrow,
    ArrayRef<Token> Args, SourceRange Site, StringRef DumpKind,
    const ConstevalBlockDecl **Block) {
  // A call of a constructor declaration (for class template argument
  // deduction) that was read at
  // the definition is not run again by a read of the member list.
  for (const ClassMemberRead &Read : llvm::reverse(ClassMemberReads))
    if (const TokenSequence *Once = Read.Once.lookup(NameLoc))
      return Once;
  const TokenSequence *Expansion =
      callMacroNow(Sc, R, CallSS, Name, NameLoc, TemplateArgs, ReceiverTokens,
                   IsArrow, Args, Site, DumpKind, Block);
  if (CollectingOnce && Expansion)
    CollectingOnce->push_back({NameLoc, Expansion});
  return Expansion;
}

const TokenSequence *SemaTokenInjection::callMacroNow(
    Scope *Sc, LookupResult &R, CXXScopeSpec &CallSS, DeclarationName Name,
    SourceLocation NameLoc, const TemplateArgumentListInfo *TemplateArgs,
    ArrayRef<Token> ReceiverTokens, bool IsArrow,
    ArrayRef<Token> Args, SourceRange Site, StringRef DumpKind,
    const ConstevalBlockDecl **Block) {
  Sema &S = SemaRef;
  // The call is a constant expression of its own wherever it is written
  // (also in a template: the macro sees tokens, never dependent values).
  EnterExpressionEvaluationContext Eval(
      S, Sema::ExpressionEvaluationContext::ConstantEvaluated);
  SourceLocation Loc = Site.getBegin();
  ExprResult Recv, ArgSeq;
  Recv = ActOnTokenSequenceLiteral(Loc, Site, ReceiverTokens, {});
  if (Recv.isInvalid())
    return nullptr;
  ArgSeq = ActOnTokenSequenceLiteral(Loc, Site, Args, {});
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
  // The call means (consteval { queue_injection(impl(...)); }): the
  // implementation runs as part of a consteval block of its own, so what it
  // queues itself goes to the call too, before what it returns.
  InjectionSource Source;
  if (Block && Call.isUsable()) {
    Source.Block = ConstevalBlockDecl::Create(S.Context, S.CurContext, Loc,
                                              Call.get());
    *Block = Source.Block;
    if (std::exchange(OperatorMacroCall, false))
      OperatorMacroBlocks.insert(Source.Block);
  }
  const TokenSequence *Expansion = evaluateMacroCall(
      Call, SeqTy, Name, NameLoc, Site, DumpKind, /*DumpTarget=*/StringRef(),
      Block && Call.isUsable() ? &Source : nullptr);
  MacroCallArrows.pop_back();
  return Expansion;
}

void SemaTokenInjection::addNonMemberOperatorMacros(
    OverloadedOperatorKind Op, SourceLocation OpLoc, ArrayRef<Expr *> Args,
    OverloadCandidateSet &CandidateSet) {
  // Only for an expression the parser builds (the scope of the lookup is the
  // parser's current scope), and in the substitutions that probe which
  // operator macro known operands select (a scope for any operator);
  // elsewhere, such as in an instantiation, a macro is not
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

/// Whether \p ND is an operator macro declared with one parameter and '...'.
static bool isRawBracketMacro(const NamedDecl *ND) {
  const FunctionDecl *FD = ND->getUnderlyingDecl()->getAsFunction();
  return FD && FD->hasAttr<TIMacroAttr>() && FD->isVariadic() &&
         FD->getNumParams() == 1;
}

FunctionDecl *SemaTokenInjection::selectRawBracketMacro(
    OverloadedOperatorKind Op, SourceLocation OpLoc, Expr *Object,
    bool &Ambiguous) {
  Ambiguous = false;
  Sema &S = SemaRef;
  // Nothing to select before an operator macro is declared.
  if (!OperatorMacros)
    return nullptr;
  // A placeholder (an unresolved overload set, a builtin function named
  // in parentheses) has no type whose associated classes could be looked in.
  if (Object->isTypeDependent() || Object->containsErrors() ||
      Object->getType().isNull() || Object->hasPlaceholderType())
    return nullptr;
  Expr *Args[] = {Object};
  UnresolvedSet<16> Fns, Raw;
  // As for the other operators: unqualified lookup and
  // argument-dependent lookup, never the class of the object.
  if (Scope *Sc = S.getCurScope())
    S.LookupOverloadedOperatorName(Op, Sc, Fns);
  DeclarationName Name = getASTContext().DeclarationNames.getCXXOperatorName(Op);
  ADLResult ADL;
  S.ArgumentDependentLookup(Name, OpLoc, Args, ADL);
  for (NamedDecl *ND : Fns)
    if (isRawBracketMacro(ND))
      Raw.addDecl(ND);
  for (NamedDecl *ND : ADL)
    if (isRawBracketMacro(ND) &&
        llvm::none_of(Raw, [&](const NamedDecl *X) {
          return X->getUnderlyingDecl()->getCanonicalDecl() ==
                 ND->getUnderlyingDecl()->getCanonicalDecl();
        }))
      Raw.addDecl(ND);
  if (Raw.empty())
    return nullptr;
  OverloadCandidateSet CS(OpLoc, OverloadCandidateSet::CSK_Operator);
  S.AddNonMemberOperatorCandidates(Raw, Args, CS);
  OverloadCandidateSet::iterator Best;
  switch (CS.BestViableFunction(S, OpLoc, Best)) {
  case OR_Success:
  // A deleted macro that is chosen is an error (ActOnOperatorMacro); the
  // brackets have no other meaning then.
  case OR_Deleted:
    return Best->Function;
  case OR_Ambiguous:
    // An ambiguous choice is an error.
    S.Diag(OpLoc, diag::err_ovl_ambiguous_oper_unary)
        << getOperatorSpelling(Op) << Object->getType()
        << Object->getSourceRange();
    CS.NoteCandidates(S, Args, CS.CompleteCandidates(S, OCD_AmbiguousCandidates,
                                                     Args, OpLoc));
    Ambiguous = true;
    return nullptr;
  default:
    return nullptr;
  }
}

const TokenSequence *SemaTokenInjection::ActOnOperatorMacro(
    Scope *Sc, FunctionDecl *Macro, ArrayRef<Token> Receiver,
    ArrayRef<Token> Args, SourceLocation OpLoc, SourceRange Site) {
  // As for the other macro calls (ActOnMacroCall): the errors of the
  // evaluation are reported, also in a tentative parse.
  Sema::NonSFINAEContext Reported(SemaRef);
  if (diagnoseDeletedMacro(SemaRef, Macro, OpLoc))
    return nullptr;
  FunctionDecl *Impl = getMacroImplementation(Macro);
  // An erroneous implementation has been diagnosed at the declaration.
  if (!Impl)
    return nullptr;
  LookupResult R(SemaRef, DeclarationNameInfo(Impl->getDeclName(), OpLoc),
                 Sema::LookupOrdinaryName);
  R.addDecl(Impl);
  R.resolveKind();
  CXXScopeSpec NoSS;
  // It runs as part of a consteval block of its own, as every
  // macro call; its input is at the end.
  llvm::SaveAndRestore InOperator(OperatorMacroCall, true);
  const ConstevalBlockDecl *Block = nullptr;
  return callMacro(Sc, R, NoSS, Macro->getDeclName(), OpLoc,
                   /*TemplateArgs=*/nullptr, Receiver,
                   /*IsArrow=*/false, Args, Site, "macro:operator", &Block);
}

namespace {
/// Prints an element of a function parameter pack as name#index
/// (display_string_of of an element token).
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
  if (!S.getLangOpts().ProcMacro || !OperatorMacros || OpLoc.isInvalid() ||
      Operands.empty() ||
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
  // One expression where the substitution is, parsed without template
  // parameter bindings.
  InjectionSite At;
  At.Context = S.CurContext;
  At.Loc = OpLoc;
  At.LookupMark = getOperatorDefinitionMark();
  llvm::SaveAndRestore<const FunctionDecl *> Expanding(ExpandingOperatorMacro,
                                                      Macro);
  return H->InjectExpressionAtInstantiation(Expansion, Site, At, Macro);
}

void SemaTokenInjection::diagnoseUncapturedInExpansion(
    SourceLocation Loc, const ValueDecl *Var, SourceLocation LambdaLoc) {
  // The innermost macro call the expansion at Loc comes from: the called
  // macro whose name is first within the call (an argument may hold calls).
  SourceManager &SM = SemaRef.getSourceManager();
  const FunctionDecl *Macro = nullptr;
  for (SourceLocation L = Loc; L.isMacroID() && !Macro;
       L = SM.getImmediateMacroCallerLoc(L)) {
    if (SM.isMacroArgExpansion(L))
      continue;
    const SrcMgr::ExpansionInfo &Expansion =
        SM.getSLocEntry(SM.getFileID(L)).getExpansion();
    if (Expansion.getKind() != SrcMgr::ExpansionKind::MacroCall)
      continue;
    SourceLocation Begin = Expansion.getExpansionLocStart(),
                   End = Expansion.getExpansionLocEnd(), First;
    for (const auto &[Raw, M] : CalledMacros) {
      SourceLocation Name = SourceLocation::getFromRawEncoding(Raw);
      if (!SM.isPointWithin(Name, Begin, End) ||
          (First.isValid() && !SM.isBeforeInTranslationUnit(Name, First)))
        continue;
      First = Name;
      Macro = M;
    }
  }
  // (Tokens that an implementation queued are located at the call as an
  // injection, not as the call's expansion.)
  Diag(Loc, diag::err_ti_uncaptured_in_expansion)
      << (Macro ? 0 : 2) << Macro << Var;
  Diag(LambdaLoc, diag::note_lambda_decl);
}

bool SemaTokenInjection::diagnoseUncapturedInOperatorExpansion(
    DeclarationName Name, SourceLocation Loc) {
  Sema &S = SemaRef;
  if (!ExpandingOperatorMacro || !isLambdaCallOperator(S.CurContext))
    return false;
  // The functions the lambda is in, innermost first.
  for (DeclContext *DC = S.CurContext->getParent(); DC; DC = DC->getParent()) {
    auto *FD = dyn_cast<FunctionDecl>(DC);
    if (!FD)
      continue;
    const VarDecl *Found = nullptr;
    for (const ParmVarDecl *PVD : FD->parameters())
      if (PVD->getDeclName() == Name)
        Found = PVD;
    for (const Decl *D : FD->decls())
      if (const auto *VD = dyn_cast<VarDecl>(D);
          VD && VD->getDeclName() == Name && VD->isLocalVarDecl())
        Found = VD;
    if (!Found)
      continue;
    Diag(Loc, diag::err_ti_uncaptured_in_expansion)
        << /*operator macro=*/1 << ExpandingOperatorMacro << Found;
    Diag(cast<Decl>(S.CurContext->getParent())->getBeginLoc(),
         diag::note_lambda_decl);
    Diag(Found->getLocation(), diag::note_declared_at);
    return true;
  }
  return false;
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
    } else if (!Result.alreadyDiagnosed() &&
               !diagnoseEscapedMetaException(Result.Notes, NameLoc,
                                             /*AtCall=*/true) &&
               !diagnoseLibraryFailure(Result.Notes, NameLoc)) {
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
        /*Decorated=*/nullptr, Name.getAsString());
  if (Dump)
    Dump->record(DumpLevel, DumpKind,
                 Macro ? Macro->getQualifiedNameAsString() : Name.getAsString(),
                 DumpTarget, NameLoc, /*Extra=*/"", Expansion);
  return Expansion;
}
