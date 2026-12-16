//===--- Function.h - Bytecode function for the VM --------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "Function.h"
#include "Program.h"
#include "clang/AST/ASTLambda.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclCXX.h"

using namespace clang;
using namespace clang::interp;

/// Whether \p D is in libstdc++'s namespace __gnu_cxx, whose char_traits
/// template std::char_traits forwards to in constant evaluation and the
/// std::char_traits of other character types derive from.
static bool isInGnuCxxNamespace(const Decl *D) {
  const auto *NS = dyn_cast<NamespaceDecl>(D->getDeclContext());
  while (NS && NS->isInline())
    NS = dyn_cast<NamespaceDecl>(NS->getDeclContext());
  return NS && NS->getIdentifier() && NS->getName() == "__gnu_cxx" &&
         NS->getDeclContext()->getRedeclContext()->isTranslationUnit();
}

/// Which static member of std::char_traits<C> (or libstdc++'s
/// __gnu_cxx::char_traits<C>), C a character type, \p MD is
/// (Function::StdCall).
static Function::StdCall classifyStdCall(const CXXMethodDecl *MD) {
  using K = Function::StdCall;
  if (!MD->isStatic() || !MD->getIdentifier())
    return K::None;
  const auto *Spec =
      dyn_cast<ClassTemplateSpecializationDecl>(MD->getParent());
  if (!Spec || !Spec->getIdentifier() || Spec->getName() != "char_traits" ||
      !(Spec->isInStdNamespace() || isInGnuCxxNamespace(Spec)))
    return K::None;
  const TemplateArgumentList &Args = Spec->getTemplateArgs();
  if (Args.size() != 1 || Args[0].getKind() != TemplateArgument::Type)
    return K::None;
  QualType C = Args[0].getAsType().getCanonicalType();
  if (C.hasQualifiers() || !C->isAnyCharacterType())
    return K::None;
  StringRef N = MD->getName();
  unsigned P = MD->getNumParams();
  if (N == "length")
    return P == 1 ? K::TraitsLength : K::None;
  if (P != 3)
    return K::None;
  return llvm::StringSwitch<K>(N)
      .Case("assign", K::TraitsAssign)
      .Case("copy", K::TraitsCopy)
      .Case("move", K::TraitsMove)
      .Case("compare", K::TraitsCompare)
      .Case("find", K::TraitsFind)
      .Default(K::None);
}

Function::Function(FunctionDeclTy Source, unsigned ArgSize,
                   llvm::SmallVectorImpl<ParamDescriptor> &&ParamDescriptors,
                   bool HasThisPointer, bool HasRVO, bool IsLambdaStaticInvoker)
    : Source(Source), ParamDescriptors(std::move(ParamDescriptors)),
      ArgSize(ArgSize), Kind(FunctionKind::Normal), IsValid(false),
      IsFullyCompiled(false), HasThisPointer(HasThisPointer), HasRVO(HasRVO),
      HasBody(false), Defined(false) {

  if (const auto *F = dyn_cast<const FunctionDecl *>(Source)) {
    Variadic = F->isVariadic();
    Immediate = F->isImmediateFunction();
    Constexpr = F->isConstexpr();
    if (const auto *CD = dyn_cast<CXXConstructorDecl>(F)) {
      Virtual = CD->isVirtual();
      ExplicitThisPointer = CD->isExplicitObjectMemberFunction();
      Kind = CD->isCopyOrMoveConstructor() ? FunctionKind::CopyOrMoveCtor
                                           : FunctionKind::Ctor;
    } else if (const auto *CD = dyn_cast<CXXDestructorDecl>(F)) {
      ExplicitThisPointer = CD->isExplicitObjectMemberFunction();
      Virtual = CD->isVirtual();
      Kind = FunctionKind::Dtor;
    } else if (const auto *MD = dyn_cast<CXXMethodDecl>(F)) {
      ExplicitThisPointer = MD->isExplicitObjectMemberFunction();
      Virtual = MD->isVirtual();
      if (IsLambdaStaticInvoker) {
        Kind = FunctionKind::LambdaStaticInvoker;
        Constexpr = true;
      } else if (clang::isLambdaCallOperator(F))
        Kind = FunctionKind::LambdaCallOperator;
      else if (MD->isCopyAssignmentOperator() || MD->isMoveAssignmentOperator())
        Kind = FunctionKind::CopyOrMoveOperator;
      StdCallKind = classifyStdCall(MD);
    } else {
      ExplicitThisPointer = false;
      Virtual = false;
    }
  } else {
    ExplicitThisPointer = false;
    Variadic = false;
    Virtual = false;
    Immediate = false;
    Constexpr = false;
  }
}

SourceInfo Function::getSource(CodePtr PC) const {
  assert(PC >= getCodeBegin() && "PC does not belong to this function");
  assert(PC <= getCodeEnd() && "PC Does not belong to this function");
  assert(hasBody() && "Function has no body");
  unsigned Offset = PC - getCodeBegin();
  return SrcMap.findSourceForOffset(Offset);
}

std::optional<ExceptionTableEntry>
Function::findCatchHandler(unsigned CodeOffset, const Type *Ty,
                           const ASTContext &ASTCtx) const {
  for (const auto &E : ExceptionTable) {
    if (CodeOffset >= E.CodeStart && CodeOffset <= E.CodeEnd &&
        E.canCatch(Ty, ASTCtx))
      return E;
  }
  return std::nullopt;
}
