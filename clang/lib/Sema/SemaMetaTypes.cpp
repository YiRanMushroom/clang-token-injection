//===--- SemaMetaTypes.cpp - Sema for metafunctions: Types ----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Sema for the types, traits and layout metafunction builtins (G5): the checks
// of their calls and the MetaSemaImpl services the group uses.
//
//===----------------------------------------------------------------------===//

#include "SemaMetaImpl.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Expr.h"
#include "clang/AST/ExprCXX.h"
#include "clang/Basic/Builtins.h"
#include "clang/Sema/Sema.h"

using namespace clang;

namespace {
/// Runs a tentative Sema action quietly: under a SFINAE trap, with every
/// diagnostic suppressed, since some errors of type traits are not SFINAE
/// errors (an incomplete type where the trait needs a complete one is
/// NoSFINAE) and would otherwise be reported as errors of the program. Any
/// error, reported or not, makes the action fail.
class QuietTrap {
  Sema::SFINAETrap Trap;
  DiagnosticsEngine &Diags;
  DiagnosticErrorTrap Errors;
  bool PrevSuppress;

public:
  explicit QuietTrap(Sema &S)
      : Trap(S), Diags(S.getDiagnostics()), Errors(Diags),
        PrevSuppress(Diags.getSuppressAllDiagnostics()) {
    Diags.setSuppressAllDiagnostics(true);
  }
  ~QuietTrap() { Diags.setSuppressAllDiagnostics(PrevSuppress); }
  QuietTrap(const QuietTrap &) = delete;
  QuietTrap &operator=(const QuietTrap &) = delete;

  bool failed() const {
    return Trap.hasErrorOccurred() || Errors.hasErrorOccurred();
  }
};
} // namespace

bool clang::checkMetaTypesCall(Sema &S, unsigned BuiltinID, CallExpr *TheCall,
                               bool &Handled) {
  return false;
}

// The trait is built as the corresponding __is_* / __has_* expression would
// be, quietly (QuietTrap): an ill-formed use (an incomplete type where the
// trait needs a complete one) is an error of the metafunction call, not of
// the program.
std::optional<bool> MetaSemaImpl::evaluateTypeTrait(TypeTrait Kind,
                                                    ArrayRef<QualType> Args,
                                                    SourceLocation Loc) {
  // A dependent class of a template (its pattern, as the scope of template
  // code, or a specialization of a class template) is a class, a union or an
  // enumeration whatever its arguments.
  if (Args.size() == 1 && Args[0]->isDependentType() &&
      (Kind == UTT_IsClass || Kind == UTT_IsUnion || Kind == UTT_IsEnum)) {
    const TagDecl *TD = Args[0]->getAsTagDecl();
    if (const auto *TST = Args[0]->getAs<TemplateSpecializationType>();
        !TD && TST)
      if (const auto *CTD = dyn_cast_or_null<ClassTemplateDecl>(
              TST->getTemplateName().getAsTemplateDecl()))
        TD = CTD->getTemplatedDecl();
    if (TD)
      return Kind == UTT_IsEnum    ? isa<EnumDecl>(TD)
             : Kind == UTT_IsUnion ? TD->isUnion()
                                   : isa<RecordDecl>(TD) && !TD->isUnion();
  }
  SmallVector<TypeSourceInfo *, 4> TInfos;
  for (QualType T : Args)
    TInfos.push_back(S.Context.getTrivialTypeSourceInfo(T, Loc));
  QuietTrap Trap(S);
  ExprResult R = S.BuildTypeTrait(Kind, Loc, TInfos, Loc);
  if (R.isInvalid() || Trap.failed())
    return std::nullopt;
  const auto *TTE = cast<TypeTraitExpr>(R.get());
  if (TTE->isValueDependent())
    return std::nullopt;
  return TTE->getBoolValue();
}

// As the corresponding __remove_cv(T) / __decay(T) / ... type, in a SFINAE
// context (make_signed of bool is ill-formed, say).
QualType MetaSemaImpl::transformType(UnaryTransformType::UTTKind Kind,
                                     QualType T, SourceLocation Loc) {
  QuietTrap Trap(S);
  QualType R = S.BuildUnaryTransformType(T, Kind, Loc);
  if (R.isNull() || Trap.failed())
    return QualType();
  return R;
}
