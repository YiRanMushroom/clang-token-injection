//===--- MetaAccess.cpp - Metafunctions: Access ---------------------------===//
//
// Copyright 2025 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The access contexts metafunction builtins (G4), for the bytecode constant
// evaluator. Builtins: clang/include/clang/Basic/BuiltinsMetaAccess.td.
//
// Adapted from bloomberg/clang-p2996, branch p2996, commit 562409c7942,
// clang/lib/AST/ExprConstantMeta.cpp: is_ACCESS / is_ClassMember_ACCESS and
// is_public, is_protected, is_private (lines 3962-4070), current_access_context
// (6868-6890) and is_accessible (6892-7041). Differences: the scope of
// access_context::current() is the function that called current() (from the
// evaluator's call stack; the fork's StackLocationExpr), or Sema's current
// context at the top of the evaluation; members of a class being defined can
// be checked (consteval blocks query the class they are in; the fork refuses);
// a designating class that is not a complete class type fails with a note;
// is_accessible is also the G3 -> G4 hook meta::isAccessibleIn of the member
// queries.
//
//===----------------------------------------------------------------------===//

#include "MetaEval.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/ASTLambda.h"
#include "clang/AST/CXXInheritance.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/MetaSema.h"
#include "clang/Basic/Builtins.h"

using namespace clang;
using namespace clang::meta;

/// The declaration of the class member \p R reflects, or null if \p R does
/// not reflect a class member: a member variable, function, data member,
/// enumerator of an unscoped enumeration in a class, nested type, member alias
/// or member template.
static NamedDecl *getClassMemberDecl(ReflectionValue R) {
  const NamedDecl *D = nullptr;
  switch (R.getKind()) {
  case ReflectionKind::Declaration:
    D = R.castAsDeclaration();
    break;
  case ReflectionKind::Type:
    D = findTypeDecl(R.castAsType());
    break;
  case ReflectionKind::Template:
    D = R.castAsTemplate().getAsTemplateDecl();
    break;
  case ReflectionKind::Macro:
    D = R.castAsMacro();
    break;
  default:
    return nullptr;
  }
  if (!D || !D->getDeclContext() ||
      !D->getDeclContext()->getNonTransparentContext()->isRecord())
    return nullptr;
  return const_cast<NamedDecl *>(D);
}

/// The access of a class member: that of the outermost declaration whose
/// context is not transparent (an enumerator of an unscoped enumeration has
/// the access of its enumeration).
static AccessSpecifier getMemberAccess(const NamedDecl *D) {
  while (D->getDeclContext()->isTransparentContext())
    D = cast<NamedDecl>(D->getDeclContext());
  return D->getAccess();
}

// Adapted from clang-p2996 is_ClassMember_ACCESS.
static bool hasAccess(ReflectionValue R, AccessSpecifier AS) {
  if (R.isBaseSpecifier())
    return R.castAsBaseSpecifier()->getBaseSpecifier()->getAccessSpecifier() ==
           AS;
  if (const NamedDecl *D = getClassMemberDecl(R))
    return getMemberAccess(D) == AS;
  return false;
}

/// The declaration context the scope of an access context designates (a
/// function, class or namespace); null after failing.
static DeclContext *getScopeContext(MetaContext &Ctx, ReflectionValue Scope) {
  const Decl *D = nullptr;
  if (Scope.isType()) {
    if (CXXRecordDecl *RD =
            Scope.castAsType().getCanonicalType()->getAsCXXRecordDecl())
      D = RD->getDefinition() ? RD->getDefinition() : RD;
  } else if (Scope.isNamespace()) {
    D = Scope.castAsNamespace();
    if (const auto *A = dyn_cast<NamespaceAliasDecl>(D))
      D = A->getNamespace();
  } else if (Scope.isDeclaration()) {
    D = dyn_cast<FunctionDecl>(Scope.castAsDeclaration());
  }
  if (!D) {
    failExpectedReflection(Ctx, "a function, class or namespace", Scope);
    return nullptr;
  }
  return const_cast<DeclContext *>(cast<DeclContext>(D));
}

/// The definition of the class \p Designating reflects, instantiated if need
/// be; null after failing (the precondition of access_context::via).
static CXXRecordDecl *getDesignatingClass(MetaContext &Ctx,
                                          ReflectionValue Designating) {
  CXXRecordDecl *RD =
      Designating.isType()
          ? Designating.castAsType().getCanonicalType()->getAsCXXRecordDecl()
          : nullptr;
  if (RD)
    if (MetaSema *Sema = Ctx.getMetaSema())
      Sema->ensureInstantiated(RD, Ctx.getCallRange());
  if (RD)
    RD = RD->getDefinition();
  if (!RD)
    failExpectedReflection(Ctx, "a complete class type", Designating);
  return RD;
}

bool meta::isAccessibleIn(MetaContext &Ctx, ReflectionValue R,
                          ReflectionValue Scope, ReflectionValue Designating,
                          bool &Accessible) {
  MetaSema *Sema = Ctx.requireMetaSema();
  if (!Sema)
    return false;
  DeclContext *AccessDC = getScopeContext(Ctx, Scope);
  if (!AccessDC)
    return false;
  CXXRecordDecl *NamingCls = nullptr;
  if (!Designating.isNull() &&
      !(NamingCls = getDesignatingClass(Ctx, Designating)))
    return false;

  if (R.isBaseSpecifier()) {
    // A direct base class relationship: the base, reached from the derived
    // class along this one base-specifier.
    const ReflectedBaseSpecifier *B = R.castAsBaseSpecifier();
    const CXXBaseSpecifier *BS = B->getBaseSpecifier();
    CXXBasePath Path;
    Path.push_back(CXXBasePathElement{BS, B->getDerived(), 0});
    Path.Access = BS->getAccessSpecifier();
    Accessible = Sema->isAccessibleBase(
        BS->getType(), Ctx.getASTContext().getCanonicalTagType(B->getDerived()),
        Path, AccessDC, Ctx.getLoc());
    return true;
  }

  NamedDecl *D = getClassMemberDecl(R);
  assert(D && "access of something other than a class member or a base");
  if (!NamingCls)
    NamingCls =
        cast<CXXRecordDecl>(D->getDeclContext()->getNonTransparentContext());
  Accessible = Sema->isAccessible(D, AccessDC, NamingCls);
  return true;
}

// Adapted from clang-p2996 is_accessible ([meta.reflection.access.queries]):
// only class members and direct base class relationships are checked, and
// nothing is in the unchecked context (a null scope).
static bool evaluateIsAccessible(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                                 APValue &Result) {
  ReflectionValue R = Args[0].getReflection();
  ReflectionValue Scope = Args[1].getReflection();
  bool Accessible = true;
  if (!Scope.isNull() && (R.isBaseSpecifier() || getClassMemberDecl(R)) &&
      !isAccessibleIn(Ctx, R, Scope, Args[2].getReflection(), Accessible))
    return false;
  Result = Ctx.makeBool(Accessible);
  return true;
}

// Adapted from clang-p2996 current_access_context.
bool meta::getCurrentAccessScope(MetaContext &Ctx, ReflectionValue &Scope) {
  const Decl *D = Ctx.getCallingFunction();
  if (!D) {
    MetaSema *Sema = Ctx.requireMetaSema();
    if (!Sema)
      return false;
    D = Sema->currentAccessScope();
  }
  // While a lambda declarator is parsed, its call operator has no type yet:
  // the point is in the enclosing scope (as for source_location and GCC).
  if (const auto *MD = dyn_cast<CXXMethodDecl>(D);
      MD && isLambdaCallOperator(MD) && MD->getFunctionTypeLoc().isNull())
    D = cast<Decl>(MD->getParent()->getParent());
  // An inheriting constructor has the access of its class.
  if (const auto *Ctor = dyn_cast<CXXConstructorDecl>(D);
      Ctor && Ctor->isInheritingConstructor())
    D = cast<Decl>(Ctor->getDeclContext());
  // The closest enclosing function, class or namespace. A consteval block is
  // not a scope of its own: its body is the call operator of a lambda (as
  // GCC).
  const DeclContext *DC = cast<DeclContext>(D);
  while (true) {
    while (
        !isa<FunctionDecl, RecordDecl, NamespaceDecl, TranslationUnitDecl>(DC))
      DC = DC->getParent();
    const auto *MD = dyn_cast<CXXMethodDecl>(DC);
    if (!MD || !MD->getParent()->isLambdaForConstevalBlock())
      break;
    DC = MD->getParent()->getParent();
  }
  Scope = makeDeclReflection(Ctx.getASTContext(), cast<Decl>(DC));
  return true;
}

static bool evaluateAccessContext(MetaContext &Ctx, APValue &Result) {
  ReflectionValue Scope;
  if (!getCurrentAccessScope(Ctx, Scope))
    return false;
  Result = APValue(Scope);
  return true;
}

bool meta::evaluateMetaAccess(unsigned BuiltinID, MetaContext &Ctx,
                              ArrayRef<MetaArg> Args, APValue &Result,
                              bool &Handled) {
  Handled = true;
  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_access_context:
    return evaluateAccessContext(Ctx, Result);
  case Builtin::BI__builtin_meta_is_accessible:
    return evaluateIsAccessible(Ctx, Args, Result);
  case Builtin::BI__builtin_meta_check_designating_class:
    if (!Args[0].getReflection().isNull() &&
        !getDesignatingClass(Ctx, Args[0].getReflection()))
      return false;
    Result = Args[0].getValue();
    return true;
  case Builtin::BI__builtin_meta_is_public:
    Result = Ctx.makeBool(hasAccess(Args[0].getReflection(), AS_public));
    return true;
  case Builtin::BI__builtin_meta_is_protected:
    Result = Ctx.makeBool(hasAccess(Args[0].getReflection(), AS_protected));
    return true;
  case Builtin::BI__builtin_meta_is_private:
    Result = Ctx.makeBool(hasAccess(Args[0].getReflection(), AS_private));
    return true;
  default:
    Handled = false;
    return false;
  }
}
