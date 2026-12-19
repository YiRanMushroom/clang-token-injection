//===--- MetaNames.cpp - Metafunctions: Names -----------------------------===//
//
// Copyright 2024 Bloomberg Finance L.P.
// Copyright 2026 Jump Trading LLC
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The names and source locations metafunction builtins, for both
// constant evaluators ([meta.reflection.names]): identifier_of,
// u8identifier_of, has_identifier, display_string_of, u8display_string_of,
// operator_of, source_location_of; and the hash extension. symbol_of is
// <meta> only.
// Builtins: clang/include/clang/Basic/BuiltinsMetaNames.td.
//
// Origins:
// - identifier_of, has_identifier, operator_of, source_location_of: adapted
//   from bloomberg/clang-p2996, branch p2996, commit 562409c7942
//   (clang/lib/AST/ExprConstantMeta.cpp:2698-3036, findDeclLoc and its
//   siblings at 1255-1320). Changes: one function (findIdentifier) decides
//   both identifier_of and has_identifier, so that they agree; has_identifier
//   follows [meta.reflection.names] where the fork differs (literal operators
//   and literal operator templates, direct base class relationships,
//   cv-qualified types, typedef names for linkage purposes).
// - display_string_of: adapted from brevzin/llvm-project, branch
//   compiler-explorer/barry, commit 59a728cc
//   (clang/lib/AST/ExprConstantMeta.cpp, display_string_of).
//
//===----------------------------------------------------------------------===//

#include "MetaEval.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Attr.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Expr.h"
#include "clang/AST/Mangle.h"
#include "clang/AST/MetaDirect.h"
#include "clang/AST/MetaSema.h"
#include "clang/AST/PrettyPrinter.h"
#include "clang/AST/ReflectionPreprocessor.h"
#include "clang/Basic/Builtins.h"
#include "clang/Basic/CharInfo.h"
#include "clang/Basic/Module.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Basic/TargetInfo.h"
#include "clang/Lex/Lexer.h"
#include "llvm/Support/raw_ostream.h"
#include <iterator>
#include <optional>

using namespace clang;
using namespace clang::meta;

//===----------------------------------------------------------------------===//
// identifier_of, has_identifier
//===----------------------------------------------------------------------===//

namespace {
/// Why a reflection has no identifier: the note identifier_of fails with.
struct NoIdentifier {
  unsigned DiagID;
  /// The %select of metafn_name_is_not_identifier and
  /// metafn_name_of_unnamed_singleton; otherwise -1, and the note takes the
  /// description of the reflection.
  int Select = -1;
};
} // namespace

static NoIdentifier notIdentifier(int Select) {
  return {diag::metafn_name_is_not_identifier, Select};
}
static NoIdentifier anonymous() { return {diag::metafn_anonymous_entity}; }

/// The identifier of a name: the identifier, or the ud-suffix of a literal
/// operator. Empty if there is none.
static StringRef identifierOfName(DeclarationName Name) {
  if (const IdentifierInfo *II = Name.getAsIdentifierInfo())
    return II->getName();
  if (const IdentifierInfo *II = Name.getCXXLiteralIdentifier())
    return II->getName();
  return {};
}

/// The identifier of the type \p T ([meta.reflection.names] has_identifier:
/// a type alias that is not an alias template specialization; a
/// cv-unqualified class or enumeration type that is not a template
/// specialization and is named, possibly by a typedef name for linkage
/// purposes).
static std::optional<NoIdentifier> findTypeIdentifier(QualType T,
                                                      std::string &Name) {
  if (isTemplateSpecialization(T))
    return notIdentifier(0);
  if (isTypeAliasAsReflectionName(T)) {
    if (const NamedDecl *D = findTypeDecl(T))
      Name = identifierOfName(D->getDeclName());
    return Name.empty() ? std::optional(anonymous()) : std::nullopt;
  }
  if (T.hasLocalQualifiers())
    return anonymous();
  const auto *TD = dyn_cast_or_null<TagDecl>(findTypeDecl(T));
  if (!TD)
    return anonymous();
  if (const IdentifierInfo *II = TD->getIdentifier())
    Name = II->getName();
  else if (const TypedefNameDecl *TND = TD->getTypedefNameForAnonDecl())
    Name = TND->getName();
  return Name.empty() ? std::optional(anonymous()) : std::nullopt;
}

/// The identifier of the declaration \p D, or why it has none.
static std::optional<NoIdentifier> declarationIdentifier(const ValueDecl *D,
                                                         std::string &Name) {
  if (!findTemplateOfDecl(D).isNull() || isa<VarTemplateSpecializationDecl>(D))
    return notIdentifier(0);
  switch (D->getDeclName().getNameKind()) {
  case DeclarationName::CXXConstructorName:
    return notIdentifier(1);
  case DeclarationName::CXXDestructorName:
    return notIdentifier(2);
  case DeclarationName::CXXOperatorName:
    return notIdentifier(3);
  case DeclarationName::CXXConversionFunctionName:
    return notIdentifier(4);
  default:
    break;
  }
  // A variable instantiated from a function parameter pack has none.
  if (const auto *PVD = dyn_cast<ParmVarDecl>(D)) {
    std::string ParamName;
    (void)getParameterName(PVD, ParamName);
    if (ParamName.empty())
      return anonymous();
  }
  Name = identifierOfName(D->getDeclName());
  return std::nullopt;
}

/// The identifier of the template \p TD, or why it has none.
static std::optional<NoIdentifier> templateIdentifier(const TemplateDecl *TD,
                                                      std::string &Name) {
  if (!TD)
    return anonymous();
  if (const auto *FTD = dyn_cast<FunctionTemplateDecl>(TD)) {
    if (isa<CXXConstructorDecl>(FTD->getTemplatedDecl()))
      return notIdentifier(5);
    DeclarationName::NameKind K = FTD->getDeclName().getNameKind();
    if (K == DeclarationName::CXXOperatorName)
      return notIdentifier(6);
    if (K == DeclarationName::CXXConversionFunctionName)
      return notIdentifier(7);
  }
  Name = identifierOfName(TD->getDeclName());
  return std::nullopt;
}

/// The identifier of a using-declaration: the name it introduces. An
/// operator has none, nor a using enum (it brings in the enumerators).
static std::optional<NoIdentifier>
usingDeclarationIdentifier(const NamedDecl *D, std::string &Name) {
  if (isa<UsingEnumDecl>(D))
    return notIdentifier(8);
  DeclarationName DN = D->getDeclName();
  if (DN.getNameKind() == DeclarationName::CXXOperatorName)
    return notIdentifier(3);
  Name = identifierOfName(DN);
  return std::nullopt;
}

/// The identifier of a macro: its name; an operator macro has none.
static std::optional<NoIdentifier> macroIdentifier(const FunctionDecl *FD,
                                                   std::string &Name) {
  DeclarationName DN = FD->getDeclName();
  if (DN.getNameKind() == DeclarationName::CXXOperatorName)
    return notIdentifier(3);
  // The function of a macro is named with its '!' (show!).
  Name = identifierOfName(DN);
  if (!Name.empty() && Name.back() == '!')
    Name.pop_back();
  return std::nullopt;
}

/// The identifier of \p R, before the check that it is not empty; or why it
/// has none.
static std::optional<NoIdentifier> kindIdentifier(ReflectionValue R,
                                                  std::string &Name) {
  switch (R.getKind()) {
  case ReflectionKind::Null:
    return NoIdentifier{diag::metafn_name_of_unnamed_singleton, 0};
  case ReflectionKind::Type:
    return findTypeIdentifier(R.castAsType(), Name);
  case ReflectionKind::Declaration:
    return declarationIdentifier(R.castAsDeclaration(), Name);
  case ReflectionKind::Parameter:
    if (!getParameterName(R.castAsParameter(), Name))
      return NoIdentifier{diag::metafn_inconsistent_name};
    return std::nullopt;
  case ReflectionKind::Template:
    return templateIdentifier(R.castAsTemplate().getAsTemplateDecl(), Name);
  case ReflectionKind::Namespace: {
    const Decl *D = R.castAsNamespace();
    if (isa<TranslationUnitDecl>(D))
      return NoIdentifier{diag::metafn_name_of_unnamed_singleton, 1};
    Name = identifierOfName(cast<NamedDecl>(D)->getDeclName());
    return std::nullopt;
  }
  case ReflectionKind::BaseSpecifier:
    // has_identifier(type_of(r)).
    return findTypeIdentifier(
        desugarType(R.castAsBaseSpecifier()->getBaseSpecifier()->getType(),
                    /*UnwrapAliases=*/true, /*DropCV=*/true,
                    /*DropRefs=*/false),
        Name);
  case ReflectionKind::DataMemberSpec:
    if (const IdentifierInfo *II = R.castAsDataMemberSpec()->getInfo().Name)
      Name = II->getName();
    return std::nullopt;
  case ReflectionKind::Value:
  case ReflectionKind::Object:
  case ReflectionKind::Annotation:
  case ReflectionKind::TokenSequence:
  case ReflectionKind::FunctionBody:
  case ReflectionKind::ClassDefinition:
  case ReflectionKind::BaseDescription:
  case ReflectionKind::Module:
  case ReflectionKind::Preprocessor:
    return NoIdentifier{diag::metafn_cannot_have_name};
  case ReflectionKind::UsingDeclaration:
    return usingDeclarationIdentifier(R.castAsUsingDeclaration(), Name);
  case ReflectionKind::Macro:
    return macroIdentifier(R.castAsMacro(), Name);
  }
  llvm_unreachable("unknown reflection kind");
}

/// Sets \p Name to the identifier of \p R; or returns why it has none.
/// has_identifier(R) is whether this succeeds; identifier_of(R) fails with
/// the returned note.
static std::optional<NoIdentifier>
findIdentifier(const ASTContext &C, ReflectionValue R, std::string &Name) {
  Name.clear();
  if (std::optional<NoIdentifier> Why = kindIdentifier(R, Name))
    return Why;
  if (Name.empty())
    return anonymous();
  return std::nullopt;
}

static bool evaluateIdentifierOf(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                                 APValue &Result, bool IsUtf8) {
  ASTContext &C = Ctx.getASTContext();
  ReflectionValue R = Args[0].getReflection();
  std::string Name;
  if (std::optional<NoIdentifier> Why = findIdentifier(C, R, Name)) {
    if (Why->Select >= 0)
      Ctx.fail(Why->DiagID) << Why->Select;
    else
      Ctx.fail(Why->DiagID) << describeReflection(R);
    return false;
  }
  Result = Ctx.makeStaticString(Name, IsUtf8 ? C.Char8Ty : C.CharTy);
  return true;
}

static bool evaluateHasIdentifier(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                                  APValue &Result) {
  std::string Name;
  Result = Ctx.makeBool(
      !findIdentifier(Ctx.getASTContext(), Args[0].getReflection(), Name));
  return true;
}

//===----------------------------------------------------------------------===//
// display_string_of
//===----------------------------------------------------------------------===//

/// Prints the name of template parameter \p I of \p Params, with "..." for a
/// pack; an unnamed one as <template-parameter-DEPTH-INDEX>.
static void printTemplateParamName(raw_ostream &OS,
                                   const TemplateParameterList *Params,
                                   unsigned I) {
  const NamedDecl *P = Params->getParam(I);
  if (P->getDeclName())
    OS << P->getDeclName();
  else
    OS << "<template-parameter-" << Params->getDepth() + 1 << '-' << I + 1
       << '>';
  if (P->isParameterPack())
    OS << "...";
}

/// Prints the scopes enclosing \p DC, outermost first, each followed by "::".
/// A class template is written with its parameters (C<X>), a partial
/// specialization with its arguments (C<T *>).
static void printPatternScopes(raw_ostream &OS, const DeclContext *DC,
                               const PrintingPolicy &Policy) {
  SmallVector<const NamedDecl *, 8> Scopes;
  for (; DC && !DC->isTranslationUnit(); DC = DC->getParent())
    if (const auto *ND = dyn_cast<NamedDecl>(DC))
      Scopes.push_back(ND);
  for (const NamedDecl *ND : llvm::reverse(Scopes)) {
    const auto *NS = dyn_cast<NamespaceDecl>(ND);
    if (NS && NS->isAnonymousNamespace())
      OS << "(anonymous namespace)";
    else
      ND->printName(OS, Policy);
    if (const auto *Spec = dyn_cast<ClassTemplateSpecializationDecl>(ND)) {
      const TemplateParameterList *TPL = nullptr;
      if (const auto *Partial =
              dyn_cast<ClassTemplatePartialSpecializationDecl>(Spec))
        TPL = Partial->getTemplateParameters();
      printTemplateArgumentList(OS, Spec->getTemplateArgs().asArray(), Policy,
                                TPL);
    } else if (const auto *RD = dyn_cast<CXXRecordDecl>(ND)) {
      if (const ClassTemplateDecl *CTD = RD->getDescribedClassTemplate()) {
        const TemplateParameterList *Params = CTD->getTemplateParameters();
        OS << '<';
        for (unsigned I = 0, E = Params->size(); I != E; ++I) {
          if (I)
            OS << ", ";
          printTemplateParamName(OS, Params, I);
        }
        OS << '>';
      }
    }
    OS << "::";
  }
}

/// Appends "P = A; " for each named parameter of \p Params bound by \p Args.
static void printBindings(raw_ostream &OS, const TemplateParameterList *Params,
                          const TemplateArgumentList &Args,
                          const PrintingPolicy &Policy) {
  for (unsigned I = 0, E = std::min<unsigned>(Params->size(), Args.size());
       I != E; ++I) {
    if (!Params->getParam(I)->getDeclName())
      continue;
    printTemplateParamName(OS, Params, I);
    OS << " = ";
    Args.get(I).print(
        Policy, OS,
        TemplateParameterList::shouldIncludeTypeForArgument(Policy, Params, I));
    OS << "; ";
  }
}

/// The specifiers of a signature: [static |virtual ][constexpr |consteval ].
static void printSignatureSpecifiers(raw_ostream &OS, const FunctionDecl *FD,
                                     const FunctionDecl *Pattern) {
  if (const auto *MD = dyn_cast<CXXMethodDecl>(FD)) {
    if (MD->isStatic())
      OS << "static ";
    else if (MD->isVirtual())
      OS << "virtual ";
  }
  if (Pattern->isConsteval())
    OS << "consteval ";
  else if (Pattern->isConstexprSpecified())
    OS << "constexpr ";
}

/// The declarator of the function \p FD with its return type:
/// R S<int>::f(P...)[ cv][ ref].
static std::string signatureDeclarator(const FunctionDecl *FD,
                                       const PrintingPolicy &Policy) {
  std::string Decl;
  llvm::raw_string_ostream OS(Decl);
  printPatternScopes(OS, FD->getDeclContext(), Policy);
  FD->printName(OS, Policy);
  const auto *FPT = FD->getType()->getAs<FunctionProtoType>();
  OS << '(';
  for (unsigned I = 0, E = FD->getNumParams(); I != E; ++I) {
    if (I)
      OS << ", ";
    FD->getParamDecl(I)->getType().print(OS, Policy);
  }
  if (FPT && FPT->isVariadic())
    OS << (FD->getNumParams() ? ", ..." : "...");
  OS << ')';
  if (FPT) {
    Qualifiers Quals = FPT->getMethodQuals();
    if (Quals.hasConst())
      OS << " const";
    if (Quals.hasVolatile())
      OS << " volatile";
    if (FPT->getRefQualifier() == RQ_LValue)
      OS << " &";
    else if (FPT->getRefQualifier() == RQ_RValue)
      OS << " &&";
  }
  // The return type wraps the declarator (a function returning a pointer to
  // function); constructors, destructors and conversion functions have none.
  if (!isa<CXXConstructorDecl, CXXDestructorDecl, CXXConversionDecl>(FD))
    FD->getReturnType().getAsStringInternal(Decl, Policy);
  return Decl;
}

/// The signature of a function or function template \p D:
///   [static |virtual ][constexpr |consteval ]R S<int>::f(P...)[ cv][ ref]
///   [ requires E][ [with T = A]]
/// The function is written as it is in its class: a member of a class
/// template specialization in that specialization (C<int>::f(int)). A
/// specialization of a function template is written as its template, with
/// the template's own arguments in brackets (T f(T) [with T = int]).
static void printFunctionSignature(raw_ostream &OS, const Decl *D,
                                   const PrintingPolicy &Policy) {
  if (const auto *FTD = dyn_cast<FunctionTemplateDecl>(D))
    D = FTD->getTemplatedDecl();
  const auto *FD = cast<FunctionDecl>(D);
  // The declaration printed.
  const FunctionDecl *Pattern = FD;
  if (const FunctionTemplateDecl *Primary = FD->getPrimaryTemplate())
    Pattern = Primary->getTemplatedDecl();
  printSignatureSpecifiers(OS, FD, Pattern);
  OS << signatureDeclarator(Pattern, Policy);
  if (const AssociatedConstraint &AC = Pattern->getTrailingRequiresClause()) {
    OS << " requires ";
    AC.ConstraintExpr->printPretty(OS, nullptr, Policy);
  }
  std::string With;
  llvm::raw_string_ostream WOut(With);
  if (const FunctionTemplateSpecializationInfo *FSI =
          FD->getTemplateSpecializationInfo())
    printBindings(WOut, FSI->getTemplate()->getTemplateParameters(),
                  *FSI->TemplateArguments, Policy);
  if (!With.empty()) {
    With.resize(With.size() - 2);
    OS << " [with " << With << ']';
  }
}

/// A macro declaration as written, from `consteval` to the end of the
/// implementation, its whitespace runs written as one space
/// ("consteval show!(int) = show_int").
static std::string macroDeclarationText(const ASTContext &C,
                                        const FunctionDecl *FD) {
  const SourceManager &SM = C.getSourceManager();
  SourceLocation Begin = FD->getBeginLoc(), End = FD->getEndLoc();
  if (const FunctionTemplateDecl *FTD = FD->getDescribedFunctionTemplate())
    Begin = FTD->getBeginLoc();
  if (const auto *A = FD->getAttr<TIMacroAttr>(); A && A->getImpl())
    End = A->getImpl()->getEndLoc();
  CharSourceRange Range =
      SM.getExpansionRange(CharSourceRange::getTokenRange(Begin, End));
  StringRef Text = Lexer::getSourceText(Range, SM, C.getLangOpts());
  std::string Out;
  for (char Ch : Text) {
    if (isWhitespace(Ch)) {
      if (!Out.empty() && Out.back() != ' ')
        Out += ' ';
      continue;
    }
    Out += Ch;
  }
  if (!Out.empty() && Out.back() == ' ')
    Out.pop_back();
  return Out;
}

/// The policy display strings are printed with.
static PrintingPolicy displayPolicy(const ASTContext &C) {
  PrintingPolicy Policy(C.getLangOpts());
  Policy.SuppressTagKeyword = true;
  Policy.Bool = true;
  Policy.FullyQualifiedName = true;
  Policy.UseEnumeratorsInValues = true;
  Policy.CallingConvInDeclarator = true;
  return Policy;
}

/// The display string of the namespace \p D.
static void printNamespace(raw_ostream &OS, const Decl *D,
                           const PrintingPolicy &Policy) {
  if (isa<TranslationUnitDecl>(D)) {
    OS << "(global-namespace)";
    return;
  }
  if (const auto *NS = dyn_cast<NamespaceDecl>(D);
      NS && NS->isAnonymousNamespace()) {
    OS << "(anonymous-namespace)";
    return;
  }
  cast<NamedDecl>(D)->printQualifiedName(OS, Policy);
}

static void printDisplayType(raw_ostream &OS, QualType T,
                             const PrintingPolicy &Policy) {
  if (const auto *RD = T->getAsCXXRecordDecl();
      RD && (RD->isLambda() || RD->isAnonymousStructOrUnion())) {
    OS << "(anonymous type)";
    return;
  }
  const TypeAliasTemplateDecl *ATD = nullptr;
  if (const auto *TT = dyn_cast<TypedefType>(T.getTypePtr()))
    if (const auto *TAD = dyn_cast<TypeAliasDecl>(TT->getDecl()))
      ATD = TAD->getDescribedAliasTemplate();
  if (ATD)
    ATD->printQualifiedName(OS, Policy);
  else
    T.print(OS, Policy);
}

static void printDisplayTemplate(raw_ostream &OS, TemplateName TN,
                                 const PrintingPolicy &Policy) {
  const TemplateDecl *TD = TN.getAsTemplateDecl();
  if (!TD) {
    TN.print(OS, Policy);
    return;
  }
  if (const auto *FTD = dyn_cast<FunctionTemplateDecl>(TD);
      FTD && FTD->getTemplatedDecl()->isOverloadedOperator()) {
    OS << "operator template";
    return;
  }
  TD->printQualifiedName(OS, Policy);
}

static void printDisplayDeclaration(raw_ostream &OS, const ValueDecl *D,
                                    const PrintingPolicy &Policy) {
  if (D->getDeclName().getNameKind() !=
      DeclarationName::CXXLiteralOperatorName) {
    D->printQualifiedName(OS, Policy);
    return;
  }
  D->printNestedNameSpecifier(OS, Policy);
  OS << "operator\"\"" << D->getDeclName().getCXXLiteralIdentifier()->getName();
}

/// A value, or an object. A whole template parameter object (reflect_constant
/// of a class value) displays as its value, S{lib::e1, 3}; another object as
/// the object it designates (lib::t.lib::T::a[1]), its lvalue printed as a
/// reference, without '&'.
static void printDisplayConstant(raw_ostream &OS, const ASTContext &C,
                                 const ReflectedConstant *RC,
                                 const PrintingPolicy &Policy) {
  const APValue &V = RC->getValue();
  if (RC->isObject() && V.isLValue() && V.hasLValuePath() &&
      V.getLValuePath().empty() && V.getLValueOffset().isZero())
    if (const auto *TPO = dyn_cast_if_present<TemplateParamObjectDecl>(
            V.getLValueBase().dyn_cast<const ValueDecl *>())) {
      QualType T = TPO->getType().getUnqualifiedType();
      // A value of a type structural by its interface.
      if (C.printStructuralInterfaceValue(OS, Policy, T, TPO->getValue()))
        return;
      // printPretty writes only the braces of a class value: the class is
      // named first.
      if (T->isRecordType())
        T.print(OS, Policy);
      TPO->getValue().printPretty(OS, Policy, T, &C);
      return;
    }
  V.printPretty(OS, Policy,
                RC->isObject() ? C.getLValueReferenceType(RC->getType())
                               : RC->getType(),
                &C);
}

/// A using-declaration in its qualified form: using impl::f, using enum
/// impl::E.
static void printUsingDeclaration(raw_ostream &OS, const NamedDecl *D,
                                  const PrintingPolicy &Policy) {
  if (const auto *UED = dyn_cast<UsingEnumDecl>(D)) {
    OS << "using enum ";
    if (NestedNameSpecifier Q = UED->getQualifier())
      Q.print(OS, Policy);
    OS << UED->getEnumDecl()->getName();
    return;
  }
  const auto *UD = cast<UsingDecl>(D);
  OS << "using ";
  if (NestedNameSpecifier Q = UD->getQualifier())
    Q.print(OS, Policy);
  OS << UD->getNameInfo().getAsString();
}

/// The display string of \p R. A reflection prints the same wherever it is
/// printed: entities and the types that name them are written with their
/// fully qualified names (lib::pt, lib::S::m, lib::C<int>::In), not as
/// written at the call site. A class template specialization is written with
/// its arguments; a declaration in a function body is written unqualified.
static std::string displayString(const ASTContext &C, ReflectionValue R) {
  std::string Out;
  llvm::raw_string_ostream OS(Out);
  PrintingPolicy Policy = displayPolicy(C);
  switch (R.getKind()) {
  case ReflectionKind::Null:
    return "(null-reflection)";
  case ReflectionKind::Namespace:
    printNamespace(OS, R.castAsNamespace(), Policy);
    break;
  case ReflectionKind::Type:
    printDisplayType(OS, R.castAsType(), Policy);
    break;
  case ReflectionKind::Template:
    printDisplayTemplate(OS, R.castAsTemplate(), Policy);
    break;
  case ReflectionKind::Declaration:
    printDisplayDeclaration(OS, R.castAsDeclaration(), Policy);
    break;
  case ReflectionKind::Parameter:
    R.castAsParameter()->printName(OS, Policy);
    break;
  case ReflectionKind::BaseSpecifier:
    R.castAsBaseSpecifier()->getBaseSpecifier()->getType().print(OS, Policy);
    break;
  case ReflectionKind::Value:
  case ReflectionKind::Object:
    printDisplayConstant(OS, C, R.castAsConstant(), Policy);
    break;
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::Annotation:
  case ReflectionKind::TokenSequence:
    return "(reflection)";
  // Token reflections: <function-body of int f(int)> (the function with its
  // signature, see printFunctionSignature), <class-definition of C>.
  case ReflectionKind::FunctionBody:
    OS << "<function-body of ";
    printFunctionSignature(OS, R.castAsFunctionBody(), Policy);
    OS << ">";
    break;
  case ReflectionKind::ClassDefinition:
    return "<class-definition of " +
           displayString(C, ReflectionValue::makeType(C.getCanonicalTagType(
                                R.castAsClassDefinition()))) +
           ">";
  // add_base: <base description of B>.
  case ReflectionKind::BaseDescription:
    return "<base description of " +
           displayString(C, ReflectionValue::makeType(
                                R.castAsBaseDescription()->getType())) +
           ">";
  // A module: its name as written in a module-declaration (a.b, a.b:p).
  case ReflectionKind::Module:
    return R.castAsModule()->getFullModuleName();
  case ReflectionKind::Macro:
    return macroDeclarationText(C, R.castAsMacro());
  case ReflectionKind::UsingDeclaration:
    printUsingDeclaration(OS, R.castAsUsingDeclaration(), Policy);
    break;
  // A preprocessor context or part: what it is.
  case ReflectionKind::Preprocessor:
    return ReflectedPreprocessorPart::getPartName(
               R.castAsPreprocessor()->getPart())
        .str();
  }
  return Out;
}

static bool evaluateDisplayStringOf(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                                    APValue &Result, bool IsUtf8) {
  ASTContext &C = Ctx.getASTContext();
  Result = Ctx.makeStaticString(displayString(C, Args[0].getReflection()),
                                IsUtf8 ? C.Char8Ty : C.CharTy);
  return true;
}

//===----------------------------------------------------------------------===//
// operator_of
//===----------------------------------------------------------------------===//

/// The operators in the order of the enumerators of std::meta::operators
/// (op_new = 1, ...; <meta> __meta/names.h).
static constexpr OverloadedOperatorKind OperatorIndices[] = {
    OO_None,          OO_New,
    OO_Delete,        OO_Array_New,
    OO_Array_Delete,  OO_Coawait,
    OO_Call,          OO_Subscript,
    OO_Arrow,         OO_ArrowStar,
    OO_Tilde,         OO_Exclaim,
    OO_Plus,          OO_Minus,
    OO_Star,          OO_Slash,
    OO_Percent,       OO_Caret,
    OO_Amp,           OO_Pipe,
    OO_Equal,         OO_PlusEqual,
    OO_MinusEqual,    OO_StarEqual,
    OO_SlashEqual,    OO_PercentEqual,
    OO_CaretEqual,    OO_AmpEqual,
    OO_PipeEqual,     OO_EqualEqual,
    OO_ExclaimEqual,  OO_Less,
    OO_Greater,       OO_LessEqual,
    OO_GreaterEqual,  OO_Spaceship,
    OO_AmpAmp,        OO_PipePipe,
    OO_LessLess,      OO_GreaterGreater,
    OO_LessLessEqual, OO_GreaterGreaterEqual,
    OO_PlusPlus,      OO_MinusMinus,
    OO_Comma,         OO_ReturnVoid,
};

std::optional<StringRef> meta::operatorSymbol(uint64_t Value) {
  if (Value == 0 || Value >= std::size(OperatorIndices))
    return std::nullopt;
  return StringRef(getOperatorSpelling(OperatorIndices[Value]));
}

static bool evaluateOperatorOf(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                               APValue &Result) {
  ReflectionValue R = Args[0].getReflection();
  const FunctionDecl *FD = nullptr;
  if (R.isTemplate()) {
    if (const auto *FTD = dyn_cast_or_null<FunctionTemplateDecl>(
            R.castAsTemplate().getAsTemplateDecl()))
      FD = FTD->getTemplatedDecl();
  } else if (R.isDeclaration()) {
    FD = dyn_cast<FunctionDecl>(R.castAsDeclaration());
  }
  OverloadedOperatorKind OO = FD ? FD->getOverloadedOperator() : OO_None;
  const auto *It = llvm::find(OperatorIndices, OO);
  if (OO == OO_None || It == std::end(OperatorIndices)) {
    Ctx.fail(diag::metafn_not_an_operator) << describeReflection(R);
    return false;
  }
  Result = Ctx.makeInt(It - std::begin(OperatorIndices));
  return true;
}

//===----------------------------------------------------------------------===//
// source_location_of
//===----------------------------------------------------------------------===//

void meta::sourceLocationOf(ReflectionValue R, SourceLocation &Loc,
                            const DeclContext *&DC) {
  Loc = SourceLocation();
  DC = nullptr;
  auto FromDecl = [&](const Decl *D) {
    if (D) {
      Loc = D->getLocation();
      DC = D->getDeclContext();
    }
  };
  switch (R.getKind()) {
  case ReflectionKind::Type:
    FromDecl(findTypeDecl(R.castAsType()));
    break;
  case ReflectionKind::Declaration:
    FromDecl(R.castAsDeclaration());
    break;
  case ReflectionKind::Template:
    FromDecl(R.castAsTemplate().getAsTemplateDecl());
    break;
  case ReflectionKind::Namespace:
    FromDecl(R.castAsNamespace());
    break;
  case ReflectionKind::Parameter:
    FromDecl(R.castAsParameter());
    break;
  case ReflectionKind::BaseSpecifier: {
    const ReflectedBaseSpecifier *B = R.castAsBaseSpecifier();
    Loc = B->getBaseSpecifier()->getBeginLoc();
    DC = B->getDerived();
    break;
  }
  case ReflectionKind::Annotation:
    Loc = R.castAsAnnotation()->getLocation();
    break;
  case ReflectionKind::Null:
  case ReflectionKind::Value:
  case ReflectionKind::Object:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::TokenSequence:
  case ReflectionKind::FunctionBody:
  case ReflectionKind::ClassDefinition:
  case ReflectionKind::BaseDescription:
  case ReflectionKind::Module:
  case ReflectionKind::UsingDeclaration:
  case ReflectionKind::Macro:
  case ReflectionKind::Preprocessor:
    break;
  }
}

static bool evaluateSourceLocationOf(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                                     APValue &Result) {
  ASTContext &C = Ctx.getASTContext();
  SourceLocation Loc;
  const DeclContext *DC = nullptr;
  sourceLocationOf(Args[0].getReflection(), Loc, DC);
  // Without a location (an unnamed type, a value, the null reflection, ...),
  // a null pointer: the source_location is then the default-constructed one
  // (its properties are implementation-defined).
  if (Loc.isInvalid()) {
    QualType PtrTy = Ctx.getResultType();
    Result =
        APValue(APValue::LValueBase(),
                CharUnits::fromQuantity(C.getTargetNullPointerValue(PtrTy)),
                APValue::NoLValuePath(), /*IsNullPtr=*/true);
    return true;
  }
  if (!DC)
    DC = C.getTranslationUnitDecl();
  if (Loc.isMacroID())
    if (MetaSema *Sema = Ctx.getMetaSema())
      Sema->noteSourceLocationOf(Loc);
  // The std::source_location::__impl object __builtin_source_location() gives
  // at that location, in that context (the call's type is the type of
  // __builtin_source_location(); SemaMetaNames.cpp). Evaluated nested, so
  // that the evaluator creates the object.
  auto *SLE = new (C)
      SourceLocExpr(C, SourceLocIdentKind::SourceLocStruct, Ctx.getResultType(),
                    Loc, SourceLocation(), const_cast<DeclContext *>(DC));
  return Ctx.evaluateNested(SLE, ConstantExprKind::Normal, Result);
}

//===----------------------------------------------------------------------===//
// hash (__builtin_meta_hash; a project extension)
//===----------------------------------------------------------------------===//

// FNV-1a 64 over the Itanium mangling of the reflection as a template
// argument, from "Dm" on (the leading 'L' is not hashed; the closing 'E' is).
// The null reflection hashes to 0. A reflection without a mangling that
// identifies it (a token sequence: no identity across translation units; an
// annotation: its number depends on the order of mangling) hashes the
// mangling of its kind tag alone, "Dm" <tag> "E". A fresh mangling context
// per call keeps the value independent of earlier manglings.
static bool evaluateHash(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                         APValue &Result) {
  ASTContext &C = Ctx.getASTContext();
  ReflectionValue R = Args[0].getReflection();
  if (R.isNull()) {
    Result = Ctx.makeInt(0);
    return true;
  }
  SmallString<128> Mangled;
  llvm::raw_svector_ostream OS(Mangled);
  switch (R.getKind()) {
  case ReflectionKind::TokenSequence:
    OS << "LDmtsE";
    break;
  case ReflectionKind::Annotation:
    OS << "LDmanE";
    break;
  default: {
    std::unique_ptr<ItaniumMangleContext> MC(
        ItaniumMangleContext::create(C, C.getDiagnostics()));
    MC->mangleReflectionTemplateArg(R, OS);
    break;
  }
  }
  StringRef Bytes = Mangled;
  Bytes.consume_front("L");
  uint64_t H = 0xcbf29ce484222325ULL;
  for (unsigned char Ch : Bytes) {
    H ^= Ch;
    H *= 0x100000001b3ULL;
  }
  Result = Ctx.makeInt(H);
  return true;
}

//===----------------------------------------------------------------------===//
// linkage_name_of, has_linkage_name
//===----------------------------------------------------------------------===//

/// The variable, function, class or enumeration whose linkage name \p R asks
/// for, if it has one: an entity that is not local to its translation unit
/// (Clang's linkage is externally visible: external, module, or none but
/// visible, as a local class of an inline function), not dependent.
static const NamedDecl *getLinkageNameDecl(ReflectionValue R) {
  const NamedDecl *D = nullptr;
  if (R.isDeclaration()) {
    const ValueDecl *VD = R.castAsDeclaration();
    if (isa<VarDecl, FunctionDecl>(VD))
      D = VD;
  } else if (R.isType()) {
    QualType T = R.castAsType();
    if (!isTypeAliasAsReflectionName(T) && !T->isDependentType())
      D = T->getAsTagDecl();
  }
  if (!D || D->isInvalidDecl() || D->getDeclContext()->isDependentContext())
    return nullptr;
  if (!isExternallyVisible(D->getLinkageInternal()))
    return nullptr;
  return D;
}

static bool evaluateLinkageName(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                                APValue &Result, bool Has) {
  ReflectionValue R = Args[0].getReflection();
  const NamedDecl *D = getLinkageNameDecl(R);
  if (Has) {
    Result = Ctx.makeBool(D);
    return true;
  }
  if (!D)
    return failExpectedReflection(Ctx, "an entity with a linkage name", R);
  ASTContext &C = Ctx.getASTContext();
  // As CodeGen names the symbol (CodeGenModule::getMangledName), with the
  // target's mangling context; a class or enumeration by the name its
  // type_info has.
  std::unique_ptr<MangleContext> MC(C.createMangleContext());
  SmallString<128> Name;
  llvm::raw_svector_ostream OS(Name);
  if (const auto *TD = dyn_cast<TagDecl>(D)) {
    MC->mangleCXXRTTIName(C.getCanonicalTagType(TD), OS);
  } else if (MC->shouldMangleDeclName(D)) {
    GlobalDecl GD;
    if (const auto *CD = dyn_cast<CXXConstructorDecl>(D))
      GD = GlobalDecl(CD, Ctor_Complete);
    else if (const auto *DD = dyn_cast<CXXDestructorDecl>(D))
      GD = GlobalDecl(DD, Dtor_Complete);
    else
      GD = GlobalDecl(D);
    MC->mangleName(GD, OS);
  } else {
    OS << D->getName();
  }
  StringRef Str = Name;
  Str.consume_front("\01");
  // The Itanium type_info name is the mangling without the "_ZTS" of its
  // symbol (ItaniumRTTIBuilder::GetAddrOfTypeName).
  if (isa<TagDecl>(D) && C.getTargetInfo().getCXXABI().isItaniumFamily())
    Str.consume_front("_ZTS");
  Result = Ctx.makeStaticString(Str, C.CharTy);
  return true;
}

//===----------------------------------------------------------------------===//
// Dispatch
//===----------------------------------------------------------------------===//

bool meta::evaluateMetaNames(unsigned BuiltinID, MetaContext &Ctx,
                             ArrayRef<MetaArg> Args, APValue &Result,
                             bool &Handled) {
  Handled = true;
  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_identifier_of:
    return evaluateIdentifierOf(Ctx, Args, Result, /*IsUtf8=*/false);
  case Builtin::BI__builtin_meta_u8identifier_of:
    return evaluateIdentifierOf(Ctx, Args, Result, /*IsUtf8=*/true);
  case Builtin::BI__builtin_meta_has_identifier:
    return evaluateHasIdentifier(Ctx, Args, Result);
  case Builtin::BI__builtin_meta_display_string_of:
    return evaluateDisplayStringOf(Ctx, Args, Result, /*IsUtf8=*/false);
  case Builtin::BI__builtin_meta_u8display_string_of:
    return evaluateDisplayStringOf(Ctx, Args, Result, /*IsUtf8=*/true);
  case Builtin::BI__builtin_meta_operator_of:
    return evaluateOperatorOf(Ctx, Args, Result);
  case Builtin::BI__builtin_meta_source_location_of:
    return evaluateSourceLocationOf(Ctx, Args, Result);
  case Builtin::BI__builtin_meta_hash:
    return evaluateHash(Ctx, Args, Result);
  case Builtin::BI__builtin_meta_linkage_name_of:
    return evaluateLinkageName(Ctx, Args, Result, /*Has=*/false);
  case Builtin::BI__builtin_meta_has_linkage_name:
    return evaluateLinkageName(Ctx, Args, Result, /*Has=*/true);
  default:
    Handled = false;
    return false;
  }
}
