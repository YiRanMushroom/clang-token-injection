//===--- MetaParams.cpp - Metafunctions: Params ---------------------------===//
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
// The function parameter metafunction builtins (R8: P3096 as merged into
// C++26 [meta.reflection.queries]), for both constant evaluators.
// Builtins: clang/include/clang/Basic/BuiltinsMetaParams.td.
//
// Adapted from bloomberg/clang-p2996, branch p2996, commit 562409c7942,
// clang/lib/AST/ExprConstantMeta.cpp:6456-6516 (get_ith_parameter_of) and
// :6563-6711 (has_default_argument, is_explicit_object_parameter,
// is_function_parameter, return_type_of, variable_of), on ReflectionValue
// instead of the fork's APValue reflections; parameters_of as a query of the
// native gather adapted from brevzin/llvm-project, branch
// compiler-explorer/barry, commit 3fd186d6b4b3,
// clang/lib/AST/ExprConstantMeta.cpp (members_gather, query 7 "parameters").
// Where the fork and the working draft disagree, this follows the draft:
//   - has_default_argument is false for a reflection that is not a function
//     parameter, and for a specialization of a templated function it asks
//     the declarations of the template;
//   - variable_of requires the point of evaluation to be in the function
//     parameter scope of the function (block scopes in its body included,
//     not a lambda or a local class), and fails otherwise;
//   - parameters_of reflects the parameters of the first declaration of the
//     function, so that a parameter has one reflection whatever declaration
//     it came from; the types of a function type are reported without
//     aliases, as type_of reports them.
// has_ellipsis_parameter is is_vararg_function in C++26 (G2).
//
//===----------------------------------------------------------------------===//

#include "MetaEval.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/MetaSema.h"
#include "clang/Basic/Builtins.h"

using namespace clang;
using namespace clang::meta;

namespace {

/// The function a reflection represents (as a declaration), or null.
const FunctionDecl *getFunction(ReflectionValue R) {
  return R.isDeclaration() ? dyn_cast<FunctionDecl>(R.castAsDeclaration())
                           : nullptr;
}

/// The function type a reflection of a type represents, or null.
const FunctionType *getFunctionType(ReflectionValue R) {
  return R.isType() ? R.castAsType()->getAs<FunctionType>() : nullptr;
}

/// The type a query reports: aliases removed, cv-qualifiers and references
/// kept (as type_of, MetaMembers.cpp).
QualType reportedType(QualType T) {
  return desugarType(T, /*UnwrapAliases=*/true, /*DropCV=*/false,
                     /*DropRefs=*/false);
}

/// [meta.reflection.queries] has_default_argument: whether a declaration of
/// the function of \p PVD (of the templated function it is a specialization
/// of, if any) gives a default argument for the corresponding parameter.
/// All declarations seen so far count as reachable.
bool hasDefaultArgument(const ParmVarDecl *PVD) {
  const auto *FD = dyn_cast<FunctionDecl>(PVD->getDeclContext());
  if (!FD)
    return PVD->hasDefaultArg();
  if (const FunctionDecl *Pattern =
          FD->getTemplateInstantiationPattern(/*ForDefinition=*/false))
    FD = Pattern;
  else if (const FunctionTemplateDecl *FTD = FD->getPrimaryTemplate())
    FD = FTD->getTemplatedDecl(); // an explicit specialization
  unsigned I = PVD->getFunctionScopeIndex();
  for (const FunctionDecl *D : FD->redecls())
    if (I < D->getNumParams() && D->getParamDecl(I)->hasDefaultArg())
      return true;
  return false;
}

// Adapted from clang-p2996 return_type_of.
bool evaluateReturnTypeOf(MetaContext &Ctx, ReflectionValue R,
                          APValue &Result) {
  QualType T;
  if (const FunctionType *FT = getFunctionType(R)) {
    T = FT->getReturnType();
  } else if (const FunctionDecl *FD = getFunction(R);
             FD && declarationHasType(Ctx, FD)) {
    T = FD->getReturnType();
  } else {
    return failExpectedReflection(
        Ctx, "a function with a type, or a function type", R);
  }
  Result = APValue(ReflectionValue::makeType(reportedType(T)));
  return true;
}

/// declared_return_type_of (spec 16e): the written return type of a function
/// when it is a type alias; otherwise return_type_of.
bool evaluateDeclaredReturnTypeOf(MetaContext &Ctx, ReflectionValue R,
                                  APValue &Result) {
  if (const FunctionDecl *FD = getFunction(R);
      FD && !getFunctionType(R) && declarationHasType(Ctx, FD))
    if (QualType Alias = writtenAlias(FD->getDeclaredReturnType());
        !Alias.isNull()) {
      Result = APValue(ReflectionValue::makeType(Alias));
      return true;
    }
  return evaluateReturnTypeOf(Ctx, R, Result);
}

// Adapted from clang-p2996 variable_of.
bool evaluateVariableOf(MetaContext &Ctx, ReflectionValue R, APValue &Result) {
  if (!R.isParameter())
    return failExpectedReflection(Ctx, "a function parameter", R);
  const ParmVarDecl *PVD = R.castAsParameter();
  const auto *FD = dyn_cast<FunctionDecl>(PVD->getDeclContext());
  MetaSema *Sema = Ctx.requireMetaSema();
  if (!Sema)
    return false;
  // The point of evaluation must be in the function parameter scope of FD:
  // Sema's current context is FD itself (blocks are not declaration
  // contexts; a lambda or a local class is).
  const auto *Here = dyn_cast_or_null<FunctionDecl>(Sema->currentAccessScope());
  unsigned I = PVD->getFunctionScopeIndex();
  if (!FD || !Here || Here->getCanonicalDecl() != FD->getCanonicalDecl() ||
      I >= Here->getNumParams())
    return failExpectedReflection(
        Ctx, "a parameter of the function whose body contains the point of "
             "evaluation");
  Result = APValue(
      makeDeclReflection(Ctx.getASTContext(), Here->getParamDecl(I)));
  return true;
}

} // namespace

// Adapted from clang-p2996 get_ith_parameter_of and brevzin members_gather
// (query 7).
bool meta::gatherParameters(MetaContext &Ctx, ReflectionValue R,
                            SmallVectorImpl<ReflectionValue> &Out) {
  const FunctionDecl *FD = getFunction(R);
  // The GCC fork's extension under -fdecorators: the parameters of a
  // function template are those of its pattern, so that a decorator before
  // its template-head can name them (std::meta::set_initializer).
  if (!FD && R.isTemplate() && Ctx.getASTContext().getLangOpts().Decorators)
    if (const auto *FTD = dyn_cast_or_null<FunctionTemplateDecl>(
            R.castAsTemplate().getAsTemplateDecl()))
      FD = FTD->getTemplatedDecl();
  if (FD) {
    for (const ParmVarDecl *P : FD->getFirstDecl()->parameters())
      Out.push_back(ReflectionValue::makeParameter(P));
    return true;
  }
  if (const FunctionType *FT = getFunctionType(R)) {
    // The parameter-type-list has no top-level cv-qualifiers ([dcl.fct]);
    // the written prototype keeps them, also behind an alias.
    if (const auto *FPT = dyn_cast<FunctionProtoType>(FT))
      for (QualType T : FPT->getParamTypes())
        Out.push_back(ReflectionValue::makeType(
            desugarType(T, /*UnwrapAliases=*/true, /*DropCV=*/true,
                        /*DropRefs=*/false)));
    return true;
  }
  return failExpectedReflection(Ctx, "a function or a function type", R);
}

bool meta::evaluateMetaParams(unsigned BuiltinID, MetaContext &Ctx,
                              ArrayRef<MetaArg> Args, APValue &Result,
                              bool &Handled) {
  Handled = true;
  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_has_default_argument: {
    ReflectionValue R = Args[0].getReflection();
    Result = Ctx.makeBool(R.isParameter() &&
                          hasDefaultArgument(R.castAsParameter()));
    return true;
  }
  case Builtin::BI__builtin_meta_is_explicit_object_parameter: {
    ReflectionValue R = Args[0].getReflection();
    Result = Ctx.makeBool(R.isParameter() &&
                          R.castAsParameter()->isExplicitObjectParameter());
    return true;
  }
  case Builtin::BI__builtin_meta_is_function_parameter:
    Result = Ctx.makeBool(Args[0].getReflection().isParameter());
    return true;
  case Builtin::BI__builtin_meta_return_type_of:
    return evaluateReturnTypeOf(Ctx, Args[0].getReflection(), Result);
  case Builtin::BI__builtin_meta_declared_return_type_of:
    return evaluateDeclaredReturnTypeOf(Ctx, Args[0].getReflection(), Result);
  case Builtin::BI__builtin_meta_variable_of:
    return evaluateVariableOf(Ctx, Args[0].getReflection(), Result);
  default:
    Handled = false;
    return false;
  }
}
