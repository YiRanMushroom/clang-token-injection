//===--- MetaCommon.cpp - Shared helpers of the metafunctions -------------===//
//
// Copyright 2025 Bloomberg Finance L.P.
// Copyright 2026 Jump Trading LLC
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Helpers shared by the metafunction groups, declared in MetaEval.h.
//
// Most of them are adapted from bloomberg/clang-p2996, branch p2996, commit
// 562409c7942, clang/lib/AST/ExprConstantMeta.cpp lines 1011-1960
// ("Metafunction helper functions" and "Diagnostic helper function"), with the
// changes for the current type AST (no ElaboratedType; TagType, TypedefType,
// UsingType and TemplateSpecializationType carry their own qualifier) taken
// from brevzin/llvm-project, branch compiler-explorer/barry, commit
// 954c3daea842, same file. Each helper names its origin. They are rewritten
// onto ReflectionValue (clang/AST/Reflection.h) and MetaContext: results are
// ReflectionValues, errors go through MetaContext::fail, Sema services through
// MetaSema. Not ported: the APValue reflection constructors (makeReflection,
// SetAndSucceed*: ReflectionValue::make*), makeStrLiteral
// (MetaContext::makeStaticString), the source location finders (find*Loc),
// ensureDeclared (it creates specializations: substitution is a MetaSema
// service), ComputeResultType (a ReflectedConstant carries its type),
// MaybeUnproxy (no entity proxies) and the P3385 attribute helpers.
//
//===----------------------------------------------------------------------===//

#include "MetaEval.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Attr.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Expr.h"
#include "clang/AST/MetaDirect.h"
#include "clang/AST/MetaSema.h"
#include "clang/AST/PrettyPrinter.h"
#include "clang/AST/RecordLayout.h"
#include "clang/AST/ReflectionPreprocessor.h"
#include "clang/AST/TemplateBase.h"
#include "clang/AST/Type.h"
#include "llvm/Support/raw_ostream.h"

using namespace clang;
using namespace clang::meta;

// Templates and template arguments.

// Adapted from clang-p2996 findTemplateOfDecl.
TemplateName meta::findTemplateOfDecl(const Decl *D) {
  assert(!isa<ClassTemplateSpecializationDecl>(D) &&
         "use findTemplateOfType instead");
  TemplateDecl *TD = nullptr;
  if (const auto *FD = dyn_cast<FunctionDecl>(D)) {
    if (const FunctionTemplateSpecializationInfo *Info =
            FD->getTemplateSpecializationInfo())
      TD = Info->getTemplate();
  } else if (const auto *VD = dyn_cast<VarDecl>(D)) {
    if (const VarDecl *Pattern = VD->getTemplateInstantiationPattern())
      VD = Pattern;
    TD = VD->getDescribedVarTemplate();
  }
  return TD ? TemplateName(TD) : TemplateName();
}

/// Looks through the qualification of a template name.
static TemplateName getUnqualifiedTemplateName(TemplateName Name) {
  if (const QualifiedTemplateName *QTN = Name.getAsQualifiedTemplateName())
    return QTN->getUnderlyingTemplate();
  return Name;
}

// Adapted from clang-p2996 findTemplateOfType (no ElaboratedType).
TemplateName meta::findTemplateOfType(QualType T) {
  if (const auto *TST = dyn_cast<TemplateSpecializationType>(T))
    return getUnqualifiedTemplateName(TST->getTemplateName());
  if (const auto *CTSD = dyn_cast_or_null<ClassTemplateSpecializationDecl>(
          T->getAsCXXRecordDecl()))
    return TemplateName(CTSD->getSpecializedTemplate());
  return TemplateName();
}

// Adapted from clang-p2996 isTemplateSpecialization (no
// DependentTemplateSpecializationType on trunk).
bool meta::isTemplateSpecialization(QualType T) {
  if (isa<UsingType, TypedefType>(T))
    return false;
  return isa<TemplateSpecializationType>(T) ||
         isa_and_nonnull<ClassTemplateSpecializationDecl>(
             T->getAsCXXRecordDecl());
}

// Copied from clang-p2996 expandTemplateArgPacks.
void meta::expandTemplateArgPacks(ArrayRef<TemplateArgument> Args,
                                  SmallVectorImpl<TemplateArgument> &Out) {
  for (const TemplateArgument &Arg : Args) {
    if (Arg.getKind() == TemplateArgument::Pack)
      llvm::append_range(Out, Arg.getPackAsArray());
    else
      Out.push_back(Arg);
  }
}

// Adapted from clang-p2996 getTemplateArgumentsFromType. A class template
// specialization gives its converted arguments (default arguments included,
// constant arguments as values); only an alias template specialization or a
// dependent one gives the arguments as written.
bool meta::getTemplateArgumentsFromType(
    QualType T, SmallVectorImpl<TemplateArgument> &Out) {
  const auto *TST = dyn_cast<TemplateSpecializationType>(T);
  if (TST && TST->isTypeAlias()) {
    expandTemplateArgPacks(TST->template_arguments(), Out);
    return true;
  }
  if (const auto *CTSD = dyn_cast_or_null<ClassTemplateSpecializationDecl>(
          T->getAsCXXRecordDecl())) {
    expandTemplateArgPacks(CTSD->getTemplateArgs().asArray(), Out);
    return true;
  }
  if ((TST = T->getAs<TemplateSpecializationType>())) {
    expandTemplateArgPacks(TST->template_arguments(), Out);
    return true;
  }
  return false;
}

// Adapted from clang-p2996 getTemplateArgumentsFromDecl.
bool meta::getTemplateArgumentsFromDecl(
    const Decl *D, SmallVectorImpl<TemplateArgument> &Out) {
  if (const auto *FD = dyn_cast<FunctionDecl>(D)) {
    if (const TemplateArgumentList *Args =
            FD->getTemplateSpecializationArgs()) {
      expandTemplateArgPacks(Args->asArray(), Out);
      return true;
    }
  } else if (const auto *VTSD = dyn_cast<VarTemplateSpecializationDecl>(D)) {
    expandTemplateArgPacks(VTSD->getTemplateArgs().asArray(), Out);
    return true;
  }
  return false;
}

/// An lvalue designating the complete object or function \p D, in the form
/// the classic evaluator gives the lvalue \p D (canonical declaration, empty
/// path), so that it profiles, and thereby uniques, like reflect_object(D).
static APValue makeDeclLValue(const ValueDecl *D) {
  return APValue(APValue::LValueBase(D), CharUnits::Zero(),
                 ArrayRef<APValue::LValuePathEntry>(),
                 /*OnePastTheEnd=*/false);
}

/// The reflection of the constant template argument whose value or referent
/// is \p V, for a template parameter of type \p ParamType.
static ReflectionValue reflectConstantArgument(const ASTContext &C,
                                               QualType ParamType,
                                               const APValue &V) {
  if (ParamType->isReferenceType()) {
    // The object or function the reference refers to; a complete object has
    // the type of its declaration.
    QualType ObjType = ParamType.getNonReferenceType();
    if (V.isLValue() && V.getLValueOffset().isZero() &&
        (!V.hasLValuePath() || V.getLValuePath().empty()))
      if (const auto *D = V.getLValueBase().dyn_cast<const ValueDecl *>()) {
        if (const auto *FD = dyn_cast<FunctionDecl>(D))
          return ReflectionValue::makeDeclaration(FD);
        ObjType = D->getType().getNonReferenceType();
      }
    return ReflectionValue::makeObject(C, ObjType, V);
  }
  // The template parameter object.
  if (ParamType->isRecordType())
    return ReflectionValue::makeObject(
        C, ParamType,
        makeDeclLValue(C.getTemplateParamObjectDecl(ParamType, V)));
  return ReflectionValue::makeValue(C, ParamType, V);
}

// Adapted from clang-p2996 getNthTemplateArgument. Differences: a type is
// reflected without its aliases and an argument for a reference or class-type
// parameter as an object or function, as [meta.reflection.queries] specifies
// for template_arguments_of (the fork reflects the declaration); a
// value-dependent argument fails instead of asserting.
bool meta::reflectTemplateArgument(MetaContext &Ctx,
                                   const TemplateArgument &Arg,
                                   ReflectionValue &Result) {
  if (Arg.getKind() == TemplateArgument::Expression) {
    // Only the arguments of alias template specializations and of dependent
    // specializations are kept as written.
    const Expr *E = Arg.getAsExpr();
    if (E->isValueDependent())
      return Ctx.failUnsupported();
    QualType T = E->getType();
    APValue Value;
    if (!Ctx.evaluateNested(E,
                            T->isRecordType()
                                ? ConstantExprKind::ClassTemplateArgument
                                : ConstantExprKind::NonClassTemplateArgument,
                            Value))
      return false;
    Result = reflectConstantArgument(
        Ctx.getASTContext(),
        E->isGLValue() ? Ctx.getASTContext().getLValueReferenceType(T) : T,
        Value);
    return true;
  }
  if (Arg.getKind() == TemplateArgument::TemplateExpansion)
    return Ctx.failUnsupported();
  return reflectTemplateArgument(Ctx.getASTContext(), Arg, Result);
}

/// The reflection of the declaration template argument \p Arg.
static ReflectionValue reflectDeclarationArgument(const ASTContext &C,
                                                  const TemplateArgument &Arg) {
  QualType ParamType = Arg.getParamTypeForDecl();
  const ValueDecl *D = Arg.getAsDecl();
  if (ParamType->isMemberPointerType())
    return ReflectionValue::makeValue(
        C, ParamType, APValue(D, /*IsDerivedMember=*/false, /*Path=*/{}));
  // A class-type argument is the template parameter object itself.
  if (ParamType->isRecordType())
    return ReflectionValue::makeObject(C, D->getType(), makeDeclLValue(D));
  return reflectConstantArgument(C, ParamType, makeDeclLValue(D));
}

/// The null pointer (or null member pointer) of type \p T.
static APValue nullPointerValue(const ASTContext &C, QualType T) {
  if (T->isMemberPointerType())
    return APValue(static_cast<const ValueDecl *>(nullptr),
                   /*IsDerivedMember=*/false, /*Path=*/{});
  return APValue(APValue::LValueBase(),
                 CharUnits::fromQuantity(C.getTargetNullPointerValue(T)),
                 APValue::NoLValuePath(), /*IsNullPtr=*/true);
}

bool meta::reflectTemplateArgument(const ASTContext &C,
                                   const TemplateArgument &Arg,
                                   ReflectionValue &Result) {
  switch (Arg.getKind()) {
  case TemplateArgument::Type:
    Result = ReflectionValue::makeType(
        desugarType(Arg.getAsType(), /*UnwrapAliases=*/true, /*DropCV=*/false,
                    /*DropRefs=*/false));
    return true;
  case TemplateArgument::Template:
    Result = ReflectionValue::makeTemplate(
        getUnqualifiedTemplateName(Arg.getAsTemplate()));
    return true;
  case TemplateArgument::Declaration:
    Result = reflectDeclarationArgument(C, Arg);
    return true;
  case TemplateArgument::NullPtr:
    Result = ReflectionValue::makeValue(
        C, Arg.getNullPtrType(), nullPointerValue(C, Arg.getNullPtrType()));
    return true;
  case TemplateArgument::Integral:
    Result = ReflectionValue::makeValue(C, Arg.getIntegralType(),
                                        APValue(Arg.getAsIntegral()));
    return true;
  case TemplateArgument::StructuralValue:
    Result = reflectConstantArgument(C, Arg.getStructuralValueType(),
                                     Arg.getAsStructuralValue());
    return true;
  case TemplateArgument::Expression:
  case TemplateArgument::TemplateExpansion:
  case TemplateArgument::Pack:
    return false;
  case TemplateArgument::Null:
    llvm_unreachable("null template argument");
  }
  llvm_unreachable("unknown template argument kind");
}

// Types.

// Adapted from clang-p2996 findTypeDecl (no ElaboratedType,
// UsingType::getDecl).
NamedDecl *meta::findTypeDecl(QualType T) {
  if (const auto *TDT = dyn_cast<TypedefType>(T))
    return TDT->getDecl();
  if (const auto *UT = dyn_cast<UsingType>(T))
    return UT->getDecl();
  // Classes (injected-class-names included) and enumerations, through sugar.
  if (TagDecl *TD = T->getAsTagDecl())
    return TD;
  if (const auto *UUT = dyn_cast<UnresolvedUsingType>(T))
    return UUT->getDecl();
  if (const auto *TST = dyn_cast<TemplateSpecializationType>(T)) {
    if (auto *CTD = dyn_cast_if_present<ClassTemplateDecl>(
            TST->getTemplateName().getAsTemplateDecl())) {
      llvm::FoldingSetInsertToken InsertToken;
      return CTD->findSpecialization(TST->template_arguments(), InsertToken);
    }
    return nullptr;
  }
  if (const auto *STTP = dyn_cast<SubstTemplateTypeParmType>(T))
    return findTypeDecl(STTP->getReplacementType());
  if (const auto *DTT = dyn_cast<DecltypeType>(T))
    return findTypeDecl(DTT->getUnderlyingType());
  if (const auto *RST = dyn_cast<ReflectionSpliceType>(T);
      RST && RST->isSugared())
    return findTypeDecl(RST->getUnderlyingType());
  return nullptr;
}

QualType meta::writtenAlias(QualType Written) {
  if (Written.hasLocalQualifiers())
    return QualType();
  while (const auto *U = dyn_cast<UsingType>(Written.getTypePtr()))
    Written = U->desugar();
  return isa<TypedefType>(Written.getTypePtr()) && !Written.hasLocalQualifiers()
             ? Written
             : QualType();
}

// Adapted from clang-p2996 desugarType (no ElaboratedType, the UsingType
// condition, stop at an undeduced 'auto'). Differences: cv-qualifiers inside
// removed sugar (an alias of 'const int') are kept unless DropCV, and a
// dropped reference contributes the referenced type's qualifiers; a class or
// enumeration type named with a keyword or qualifier becomes the canonical
// tag type.
QualType meta::desugarType(QualType T, bool UnwrapAliases, bool DropCV,
                           bool DropRefs) {
  bool IsConst = false, IsVolatile = false;
  while (true) {
    IsConst |= T.isConstQualified();
    IsVolatile |= T.isVolatileQualified();
    T = QualType(T.getTypePtr(), 0);
    if (const auto *TDT = dyn_cast<TypedefType>(T); TDT && UnwrapAliases)
      T = TDT->desugar();
    else if (const auto *UT = dyn_cast<UsingType>(T); UT && UnwrapAliases)
      T = UT->desugar();
    else if (const auto *TST = dyn_cast<TemplateSpecializationType>(T);
             TST && UnwrapAliases && TST->isTypeAlias())
      T = TST->getAliasedType();
    else if (const auto *AT = dyn_cast<AutoType>(T); AT && AT->isDeduced())
      T = AT->desugar();
    else if (const auto *RT = dyn_cast<ReferenceType>(T); RT && DropRefs) {
      T = RT->getPointeeType();
      IsConst = IsVolatile = false;
    } else if (const auto *STTP = dyn_cast<SubstTemplateTypeParmType>(T))
      T = STTP->getReplacementType();
    else if (isa<TagType>(T) && !T.isCanonical())
      T = T.getCanonicalType();
    else
      break;
  }

  if (!DropCV) {
    if (IsConst)
      T = T.withConst();
    if (IsVolatile)
      T = T.withVolatile();
  }
  return T;
}

// Copied from clang-p2996 isFunctionOrMethodNoexcept.
bool meta::isFunctionOrMethodNoexcept(QualType T) {
  if (const auto *FPT = T->getAs<FunctionProtoType>()) {
    switch (FPT->getExceptionSpecType()) {
    case EST_BasicNoexcept:
    case EST_NoexceptTrue:
      return true;
    default:
      return false;
    }
  }
  return false;
}

// Copied from clang-p2996 isConstQualifiedType.
bool meta::isConstQualifiedType(QualType T) {
  bool Result = T.isConstQualified();
  // getAs, not dyn_cast: attributes on a function declarator wrap the
  // FunctionProtoType in AttributedType sugar.
  if (const auto *FPT = T->getAs<FunctionProtoType>())
    Result |= FPT->isConst();
  return Result;
}

// Copied from clang-p2996 isVolatileQualifiedType.
bool meta::isVolatileQualifiedType(QualType T) {
  bool Result = T.isVolatileQualified();
  if (const auto *FPT = T->getAs<FunctionProtoType>())
    Result |= FPT->isVolatile();
  return Result;
}

// Names.

// Adapted from clang-p2996 getTemplateName (returns the string).
std::string meta::getTemplateName(const ASTContext &C, TemplateName TName) {
  std::string Result;
  llvm::raw_string_ostream OS(Result);
  TName.print(OS, C.getPrintingPolicy(), TemplateName::Qualified::None);
  return Result;
}

// Adapted from clang-p2996 getDeclName (returns the string; accepts class
// template specializations, which are named by their own name).
std::string meta::getDeclName(const ASTContext &C, const Decl *D) {
  if (!isa<ClassTemplateSpecializationDecl>(D))
    if (TemplateName TName = findTemplateOfDecl(D); !TName.isNull())
      return getTemplateName(C, TName);

  std::string Result;
  llvm::raw_string_ostream OS(Result);
  if (const auto *ND = dyn_cast<NamedDecl>(D);
      ND && !isa<TemplateParamObjectDecl>(D))
    ND->printName(OS, C.getPrintingPolicy());
  return Result;
}

// Adapted from clang-p2996 getParameterName (inverted result: true if
// consistent; a parameter outside a function declaration, as in a trailing
// requires-clause, gives its own name instead of crashing).
bool meta::getParameterName(const ParmVarDecl *PVD, std::string &Out) {
  // Parameters instantiated from function parameter packs are not considered
  // to have identifiers.
  if (const auto *STTPT = dyn_cast<SubstTemplateTypeParmType>(PVD->getType());
      STTPT && STTPT->getPackIndex()) {
    Out.clear();
    return true;
  }

  const auto *FD = dyn_cast<FunctionDecl>(PVD->getDeclContext());
  if (!FD) {
    Out = PVD->getName();
    return true;
  }
  unsigned ParamIdx = PVD->getFunctionScopeIndex();

  // For an instantiated member, instantiating the out-of-line definition
  // replaces the parameters on the same FunctionDecl (no redeclaration is
  // added), so walking the instantiation's chain would read whichever
  // redeclaration was instantiated last. The template pattern carries the
  // full chain regardless of instantiation state, so walk that instead
  // (unless a parameter pack precedes the parameter: then the parameter
  // lists do not line up).
  if (const FunctionDecl *Pattern = FD->getTemplateInstantiationPattern();
      Pattern &&
      llvm::none_of(Pattern->parameters(), [&](const ParmVarDecl *P) {
        return P->isParameterPack() && P->getFunctionScopeIndex() <= ParamIdx;
      }))
    FD = Pattern;

  FD = FD->getMostRecentDecl();
  PVD = FD->getParamDecl(ParamIdx);

  StringRef FirstNameSeen = PVD->getName();
  for (FD = FD->getPreviousDecl(); FD; FD = FD->getPreviousDecl()) {
    PVD = FD->getParamDecl(ParamIdx);
    if (const IdentifierInfo *II = PVD->getIdentifier()) {
      if (FirstNameSeen.empty()) {
        FirstNameSeen = II->getName();
      } else if (II->getName() != FirstNameSeen) {
        Out = FirstNameSeen;
        return false;
      }
    }
  }
  Out = FirstNameSeen;
  return true;
}

// Adapted from clang-p2996 getMostRecentParmVarDecl.
const ParmVarDecl *meta::getMostRecentParmVarDecl(const ParmVarDecl *PVD) {
  const auto *FD = dyn_cast<FunctionDecl>(PVD->getDeclContext());
  if (!FD)
    return PVD;
  return FD->getMostRecentDecl()->getParamDecl(PVD->getFunctionScopeIndex());
}

// Declarations and members.

bool meta::declarationHasType(MetaContext &Ctx, const ValueDecl *VD) {
  if (isa<CXXConstructorDecl, CXXDestructorDecl, BindingDecl>(VD))
    return false;
  // A placeholder return type is deduced from the definition, instantiated if
  // needed, as a use of the function would ([dcl.spec.auto.general]/12).
  // Not deduced yet (no definition, or
  // inside it before its first return), the type is the declared one, with
  // its placeholder; so for a variable in its own initializer.
  if (const auto *FD = dyn_cast<FunctionDecl>(VD);
      FD && FD->getReturnType()->isUndeducedType())
    if (MetaSema *Sema = Ctx.getMetaSema())
      Sema->deduceReturnType(Ctx.getLoc(), const_cast<FunctionDecl *>(FD));
  return true;
}

const DeducedType *meta::getPlaceholderType(QualType T) {
  if (T.isNull())
    return nullptr;
  const auto *DT = dyn_cast<DeducedType>(T.getCanonicalType().getTypePtr());
  return DT && !DT->isDeduced() ? DT : nullptr;
}

/// Whether \p D is the first declaration of its entity in its lexical scope.
static bool isFirstInLexicalScope(const Decl *D) {
  if (D == D->getCanonicalDecl())
    return true;
  const Decl *First = nullptr;
  for (const Decl *I = D->getMostRecentDecl(); I; I = I->getPreviousDecl())
    if (I->getLexicalDeclContext() == D->getLexicalDeclContext())
      First = I;
  return D == First;
}

/// Whether \p D is the declaration that stands for its entity: the first
/// one. When that one is a friend declaration in a class (std::thread in
/// libc++, std::call_once in libstdc++), the first declaration in the
/// entity's own scope does.
static bool standsForEntity(const Decl *D) {
  const Decl *Canon = D->getCanonicalDecl();
  if (D == Canon)
    return true;
  auto InOwnScope = [](const Decl *I) {
    return I->getLexicalDeclContext()
               ->getRedeclContext()
               ->getPrimaryContext() ==
           I->getDeclContext()->getRedeclContext()->getPrimaryContext();
  };
  if (InOwnScope(Canon))
    return false;
  const Decl *FirstOwn = nullptr;
  for (const Decl *I = D->getMostRecentDecl(); I; I = I->getPreviousDecl())
    if (InOwnScope(I))
      FirstOwn = I;
  return D == FirstOwn;
}

// Adapted from clang-p2996 isReflectableDecl (no entity proxies:
// using-declarations are not visited).
bool meta::isReflectableDecl(MetaSema &Sema, Decl *D) {
  assert(D && "null declaration");

  // Only the first declaration of an entity in a lexical scope is visited.
  if (!isFirstInLexicalScope(D))
    return false;

  if (D->isLocalExternDecl())
    return false;

  // A variable the compiler made (the statements of std::meta::at_runtime,
  // a static block), or the static member function of a static block.
  if (isa<VarDecl>(D) && D->isImplicit())
    return false;
  if (auto *MD = dyn_cast<CXXMethodDecl>(D);
      MD && MD->isImplicit() && MD->isStatic())
    return false;

  if (isa<NamespaceAliasDecl>(D))
    return true;

  // A using-declaration of a namespace, a using enum too.
  if (isa<UsingDecl, UsingEnumDecl>(D))
    return D->getDeclContext()->getRedeclContext()->isFileContext();

  if (!isa<VarDecl, FunctionDecl, TypeDecl, FieldDecl, TemplateDecl,
           NamespaceDecl, TranslationUnitDecl>(D))
    return false;

  if (auto *Class = dyn_cast<CXXRecordDecl>(D))
    if (Class->isInjectedClassName() || Class->isLambda())
      return false;

  if (auto *FD = dyn_cast<FunctionDecl>(D)) {
    // A macro declaration (its return type stays decltype(auto)).
    if (FD->hasAttr<TIMacroAttr>())
      return true;
    for (FunctionDecl *R = FD->getMostRecentDecl(); R; R = R->getPreviousDecl())
      if (!R->getReturnType()->isUndeducedType() &&
          Sema.hasSatisfiedConstraints(R))
        return true;
    return false;
  }

  if (isa<ClassTemplateSpecializationDecl, VarTemplateSpecializationDecl>(D))
    return false;
  return standsForEntity(D);
}

// The declaration after D in its lexical context that also belongs there
// semantically. Explicit specializations of templates have the semantic
// context of their template, and out-of-line definitions that of their class,
// but are listed in the context they are written in: skip them, so as not to
// break redeclaration chains.
static Decl *nextOwnDeclInContext(Decl *D) {
  DeclContext *Lex = D->getLexicalDeclContext();
  do
    D = D->getNextDeclInContext();
  while (D && D->getDeclContext() != Lex);
  return D;
}

// The first declaration of a block (a namespace block, a class, a linkage
// specification) that belongs there semantically.
static Decl *firstOwnDeclInContext(DeclContext *DC) {
  Decl *D = *DC->decls_begin();
  if (D && D->getDeclContext() != DC)
    D = nextOwnDeclInContext(D);
  return D;
}

// Adapted from clang-p2996 findIterableMember. The fork also visits the
// declarations whose lexical context is elsewhere (members of a namespace
// declared outside its blocks) through a chain it adds to DeclContext; here
// iteration covers the declarations written in the blocks, and members_of of
// a namespace takes the others from the namespace's lookup table
// (Gatherer::namespaceMembers). D is a declaration written in a block
// (lexical context), as firstOwnDeclInContext gives it.
Decl *meta::findIterableMember(MetaSema &Sema, Decl *D, bool Inclusive) {
  if (!D)
    return D;
  // A declaration that belongs elsewhere is not visited; the walk goes on
  // from it (to the previous blocks of a namespace if it is the last).
  if (D->getDeclContext() != D->getLexicalDeclContext())
    Inclusive = false;

  if (Inclusive) {
    if (isReflectableDecl(Sema, D))
      return D;

    // The first declaration may be a linkage specification.
    if (auto *LSDecl = dyn_cast<LinkageSpecDecl>(D))
      if (Decl *RecD =
              findIterableMember(Sema, firstOwnDeclInContext(LSDecl), true))
        return RecD;
  }

  do {
    DeclContext *Lex = D->getLexicalDeclContext();
    D = nextOwnDeclInContext(D);

    // Namespaces: continue with the previous block of the namespace. A block
    // may begin with declarations that belong elsewhere (libstdc++'s .tcc
    // files open namespace std with out-of-line member definitions).
    if (auto *NSDecl = dyn_cast<NamespaceDecl>(Lex)) {
      while (!D && NSDecl) {
        NSDecl = NSDecl->getPreviousDecl();
        D = NSDecl ? firstOwnDeclInContext(NSDecl) : nullptr;
      }
    }

    // Descend into linkage specifications to visit the members declared in
    // them (extern "C" blocks).
    if (auto *LSDecl = dyn_cast_if_present<LinkageSpecDecl>(D))
      if (Decl *RecD =
              findIterableMember(Sema, firstOwnDeclInContext(LSDecl), true))
        return RecD;

    // Pop back out of a linkage specification entered recursively.
    if (!D && isa<LinkageSpecDecl>(Lex))
      return findIterableMember(Sema, cast<Decl>(Lex), false);
  } while (D && !isReflectableDecl(Sema, D));

  return D;
}

// Adapted from clang-p2996 parentOf (fails through MetaContext instead of
// returning a diagnostic ID).
bool meta::parentOf(MetaContext &Ctx, ReflectionValue R, const Decl *D,
                    ReflectionValue &Result) {
  if (!D) {
    Ctx.fail(diag::metafn_parent_of_undeclared) << describeReflection(R);
    return false;
  }

  bool IsExternC = false;
  if (const auto *FD = dyn_cast<FunctionDecl>(D))
    IsExternC = FD->isExternC();
  else if (const auto *VD = dyn_cast<VarDecl>(D))
    IsExternC = VD->isExternC();
  if (IsExternC) {
    Ctx.fail(diag::metafn_parent_of_extern_c) << describeReflection(R);
    return false;
  }

  const DeclContext *DC = D->getDeclContext();
  while (DC && !isa<NamespaceDecl, RecordDecl, FunctionDecl,
                    TranslationUnitDecl, EnumDecl>(DC))
    DC = DC->getParent();
  assert(DC && "declaration outside the translation unit");

  // A class or enumeration is reflected as its type.
  Result = makeDeclReflection(Ctx.getASTContext(), cast<Decl>(DC));
  return true;
}

// Copied from clang-p2996 isSpecialMember.
bool meta::isSpecialMember(const FunctionDecl *FD) {
  bool IsSpecial = false;
  if (const auto *MD = dyn_cast<CXXMethodDecl>(FD)) {
    IsSpecial = isa<CXXDestructorDecl>(MD) || MD->isCopyAssignmentOperator() ||
                MD->isMoveAssignmentOperator();

    if (const auto *CtorD = dyn_cast<CXXConstructorDecl>(MD))
      IsSpecial = IsSpecial || CtorD->isDefaultConstructor() ||
                  CtorD->isCopyConstructor() || CtorD->isMoveConstructor();
  }
  return IsSpecial;
}

// Layout.

// Copied from clang-p2996 getBitOffsetOfField.
uint64_t meta::getBitOffsetOfField(const ASTContext &C, const FieldDecl *FD) {
  const RecordDecl *Parent = FD->getParent();
  assert(Parent && "no parent for field!");
  return C.getASTRecordLayout(Parent).getFieldOffset(FD->getFieldIndex());
}

// Adapted from clang-p2996 getOffsetOfBase (returns CharUnits; takes the
// derived class, which trunk's CXXBaseSpecifier does not record).
CharUnits meta::getOffsetOfBase(const ASTContext &C,
                                const CXXRecordDecl *Derived,
                                const CXXBaseSpecifier *Base) {
  const ASTRecordLayout &Layout = C.getASTRecordLayout(Derived);

  const CXXRecordDecl *RD = Base->getType()->getAsCXXRecordDecl();
  assert(RD && "base isn't a record type?");
  return Base->isVirtual() ? Layout.getVBaseClassOffset(RD)
                           : Layout.getBaseClassOffset(RD);
}

// Diagnostics.

/// What the declaration \p D is, for a diagnostic.
static StringRef describeDeclaration(const ValueDecl *D) {
  switch (D->getDeclName().getNameKind()) {
  case DeclarationName::CXXConstructorName:
    return "a constructor";
  case DeclarationName::CXXDestructorName:
    return "a destructor";
  case DeclarationName::CXXConversionFunctionName:
    return "a conversion function";
  case DeclarationName::CXXOperatorName:
    return "an operator function";
  case DeclarationName::CXXLiteralOperatorName:
    return "a literal operator";
  default:
    break;
  }
  if (const auto *FD = dyn_cast<FieldDecl>(D)) {
    if (FD->isUnnamedBitField())
      return "an unnamed bit-field";
    if (FD->isBitField())
      return "a bit-field";
    return "a non-static data member";
  }
  if (isa<ParmVarDecl>(D))
    return "a function parameter";
  if (isa<VarDecl>(D))
    return "a variable";
  if (isa<BindingDecl>(D))
    return "a structured binding";
  if (isa<FunctionDecl>(D))
    return "a function";
  if (isa<EnumConstantDecl>(D))
    return "an enumerator";
  return "a declaration";
}

/// What the template \p TD is, for a diagnostic.
static StringRef describeTemplate(const TemplateDecl *TD) {
  if (!TD)
    return "a template";
  switch (TD->getDeclName().getNameKind()) {
  case DeclarationName::CXXConstructorName:
    return "a constructor template";
  case DeclarationName::CXXDestructorName:
    return "a destructor template";
  case DeclarationName::CXXConversionFunctionName:
    return "a conversion function template";
  case DeclarationName::CXXOperatorName:
    return "an operator function template";
  case DeclarationName::CXXLiteralOperatorName:
    return "a literal operator template";
  default:
    break;
  }
  if (isa<FunctionTemplateDecl>(TD))
    return "a function template";
  if (isa<ClassTemplateDecl>(TD))
    return "a class template";
  if (isa<TypeAliasTemplateDecl>(TD))
    return "an alias template";
  if (isa<VarTemplateDecl>(TD))
    return "a variable template";
  if (isa<ConceptDecl>(TD))
    return "a concept";
  return "a template";
}

/// What the reflected part of the preprocessor \p Part is, for a diagnostic.
static StringRef
describePreprocessor(ReflectedPreprocessorPart::PartKind Part) {
  switch (Part) {
  case ReflectedPreprocessorPart::Context:
    return "a preprocessor context";
  case ReflectedPreprocessorPart::MacroDefinitions:
    return "macro definitions";
  case ReflectedPreprocessorPart::TranslationUnit:
    return "a translation unit";
  case ReflectedPreprocessorPart::EvaluationPlace:
    return "an evaluation place";
  case ReflectedPreprocessorPart::InputPlace:
    return "an input place";
  }
  llvm_unreachable("unknown preprocessor part");
}

// Adapted from clang-p2996 DescriptionOf, for the kinds of ReflectionKind
// (articles added where the fork lacks them: "a type alias", "a function
// parameter", "an enumerator").
StringRef meta::describeReflection(ReflectionValue R) {
  switch (R.getKind()) {
  case ReflectionKind::Null:
    return "a null reflection";
  case ReflectionKind::Type:
    if (isTypeAliasAsReflectionName(R.castAsType()))
      return "a type alias";
    return "a type";
  case ReflectionKind::Object:
    return "an object";
  case ReflectionKind::Value:
    return "a value";
  case ReflectionKind::Declaration:
    return describeDeclaration(R.castAsDeclaration());
  case ReflectionKind::Template:
    return describeTemplate(R.castAsTemplate().getAsTemplateDecl());
  case ReflectionKind::Namespace: {
    const Decl *D = R.castAsNamespace();
    if (isa<TranslationUnitDecl>(D))
      return "the global namespace";
    if (isa<NamespaceAliasDecl>(D))
      return "a namespace alias";
    return "a namespace";
  }
  case ReflectionKind::Parameter:
    return "a function parameter";
  case ReflectionKind::BaseSpecifier:
    return "a base class specifier";
  case ReflectionKind::DataMemberSpec:
    return "a description of a non-static data member";
  case ReflectionKind::Annotation:
    return "an annotation";
  case ReflectionKind::TokenSequence:
    return "a token sequence";
  case ReflectionKind::FunctionBody:
    return "a function body";
  case ReflectionKind::ClassDefinition:
    return "a class definition";
  case ReflectionKind::BaseDescription:
    return "a base description";
  case ReflectionKind::Module:
    return "a module";
  case ReflectionKind::Macro:
    return "a macro";
  case ReflectionKind::UsingDeclaration:
    return "a using-declaration";
  case ReflectionKind::Preprocessor:
    return describePreprocessor(R.castAsPreprocessor()->getPart());
  }
  llvm_unreachable("unknown reflection kind");
}

// Adapted from clang-p2996 DiagnoseReflectionKind (two overloads instead of
// an empty default; returns false like every failing metafunction).
bool meta::failExpectedReflection(MetaContext &Ctx, StringRef Expected,
                                  ReflectionValue Got) {
  Ctx.fail(diag::metafn_expected_reflection_of_but_got)
      << Expected << describeReflection(Got);
  return false;
}

bool meta::failExpectedReflection(MetaContext &Ctx, StringRef Expected) {
  Ctx.fail(diag::metafn_expected_reflection_of) << Expected;
  return false;
}

namespace {
/// A what() text for the errors of one metafunction, or of every
/// metafunction when Metafunction is empty. DiagID
/// 0 matches every error of the metafunction; Arg (with HasArg) restricts the
/// first argument of the note: a string, or a %select value.
struct MetaExceptionText {
  StringRef Metafunction;
  unsigned DiagID;
  bool HasArg;
  StringRef ArgStr;
  uint64_t ArgVal;
  StringRef Text;
};
} // namespace

static constexpr MetaExceptionText forFunction(StringRef F, StringRef Text) {
  return {F, 0, false, {}, 0, Text};
}
static constexpr MetaExceptionText forError(StringRef F, unsigned DiagID,
                                            StringRef Text) {
  return {F, DiagID, false, {}, 0, Text};
}
static constexpr MetaExceptionText forErrorArg(StringRef F, unsigned DiagID,
                                               StringRef Arg, StringRef Text) {
  return {F, DiagID, true, Arg, 0, Text};
}
static constexpr MetaExceptionText
forErrorSelect(StringRef F, unsigned DiagID, uint64_t Select, StringRef Text) {
  return {F, DiagID, true, {}, Select, Text};
}

/// First match wins: the rows of one metafunction before the general ones.
static constexpr MetaExceptionText MetaExceptionTexts[] = {
    // Names.
    forFunction("identifier_of", "reflection with has_identifier false"),
    forFunction("u8identifier_of", "reflection with has_identifier false"),
    // Queries.
    forFunction("object_of", "reflection does not represent an object with "
                             "static storage duration, or a reference to such "
                             "an object"),
    // constant_of(r) is reflect_constant([: r :]): a value it cannot
    // represent fails with reflect_constant's text (the diagnostic's own).
    forError("constant_of", diag::metafn_expected_reflection_of_but_got,
             "reflection does not represent an annotation or a valid argument "
             "to a splice-expression"),
    forError("constant_of", diag::metafn_expected_reflection_of,
             "reflection does not represent an annotation or a valid argument "
             "to a splice-expression"),
    forFunction("parent_of", "reflection does not represent an entity with "
                             "parent"),
    forFunction("type_of", "reflection does not have a type"),
    forFunction("variable_of",
                "reflection does not represent parameter of current function"),
    forFunction("return_type_of", "reflection does not represent a function "
                                  "or function type with a return type"),
    forFunction("parameters_of",
                "reflection does not represent a function or function type"),
    forFunction("underlying_type",
                "reflection does not represent a complete enumeration type"),
    forFunction("has_definition", "reflection does not represent an entity "
                                  "that has a definition"),
    forFunction("linkage_name_of",
                "reflection does not represent an entity with a linkage name"),
    // Templates.
    forFunction("template_of", "reflection does not have template arguments"),
    forFunction("template_arguments_of",
                "reflection does not have template arguments"),
    forFunction("can_substitute", "invalid argument to can_substitute"),
    forFunction("substitute", "invalid argument to can_substitute"),
    forError("extract", diag::metafn_cannot_extract,
             "reflection does not represent an annotation or a valid argument "
             "to a splice-expression"),
    forError("extract", diag::metafn_extract_type_mismatch,
             "value cannot be extracted"),
    // Members.
    forFunction("members_of", "neither complete class type nor namespace"),
    forFunction("bases_of", "not a complete class type"),
    forFunction("static_data_members_of", "not a complete class type"),
    forFunction("nonstatic_data_members_of", "not a complete class type"),
    forFunction("subobjects_of", "not a complete class type"),
    forFunction("has_inaccessible_nonstatic_data_members",
                "not a complete class type"),
    forFunction("has_inaccessible_bases", "not a complete class type"),
    forFunction("has_inaccessible_subobjects", "not a complete class type"),
    forFunction("enumerators_of",
                "reflection does not represent an enumerable enumeration type"),
    forFunction("via", "via argument other than null or complete class type "
                       "reflection"),
    // Layout.
    forError("offset_of", diag::metafn_cannot_introspect_type,
             "the class is not complete yet"),
    forFunction("offset_of", "reflection unsuitable for offset_of"),
    forFunction("size_of", "reflection not suitable for size_of"),
    forFunction("alignment_of", "reflection not suitable for alignment_of"),
    forFunction("bit_size_of", "reflection not suitable for bit_size_of"),
    // Data member descriptions.
    forError("data_member_spec", diag::note_meta_name_is_keyword,
             "name is a keyword"),
    forErrorSelect("data_member_spec", diag::note_meta_data_member_spec_invalid,
                   4, "bit_width is negative"),
    forErrorSelect("data_member_spec", diag::note_meta_data_member_spec_invalid,
                   7, "alignment is not power of two"),
    // Every metafunction (the type traits, ...).
    forErrorArg("", diag::metafn_expected_reflection_of_but_got, "a type",
                "reflection does not represent a type"),
    forErrorArg("", diag::metafn_expected_reflection_of, "a type",
                "reflection does not represent a type"),
    forErrorArg("", diag::metafn_expected_reflection_of_but_got,
                "a function or a function type",
                "reflection does not represent a function or function type"),
};

std::optional<StringRef>
meta::getMetaExceptionText(const FunctionDecl *Metafunction,
                           const PartialDiagnostic &Failure) {
  StringRef Name;
  if (Metafunction && Metafunction->getIdentifier())
    Name = Metafunction->getName();
  const DiagnosticStorage *Args = Failure.getStorage();
  auto ArgMatches = [&](const MetaExceptionText &T) {
    if (!T.HasArg)
      return true;
    if (!Args || Args->NumDiagArgs == 0)
      return false;
    if (Args->DiagArgumentsKind[0] == DiagnosticsEngine::ak_std_string)
      return !T.ArgStr.empty() && Args->DiagArgumentsStr[0] == T.ArgStr;
    return T.ArgStr.empty() && Args->DiagArgumentsVal[0] == T.ArgVal;
  };
  for (const MetaExceptionText &T : MetaExceptionTexts) {
    if (!T.Metafunction.empty() && T.Metafunction != Name)
      continue;
    if (T.DiagID && T.DiagID != Failure.getDiagID())
      continue;
    if (ArgMatches(T))
      return T.Text;
  }
  return std::nullopt;
}
