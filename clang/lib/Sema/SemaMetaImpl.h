//===--- SemaMetaImpl.h - Sema services for metafunctions -------*- C++ -*-===//
//
// Copyright 2024 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  MetaSemaImpl implements MetaSema (clang/AST/MetaSema.h) on top of Sema; it
//  is handed to the constant evaluator by sema::EvalProxy. The method bodies
//  live in the file of the group that owns them (SemaMeta<Group>.cpp); the
//  general ones in SemaMetaCommon.cpp. The class is adapted from
//  MetaActionsImpl in bloomberg/clang-p2996, branch p2996, commit 562409c7942,
//  clang/lib/Sema/SemaReflect.cpp; the group files say which method bodies
//  they adapt from there.
//
//  This header also declares the Sema-side checks of metafunction builtin
//  calls (checkMetaBuiltinCall and one checkMeta<Group>Call per group).
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LIB_SEMA_SEMAMETAIMPL_H
#define LLVM_CLANG_LIB_SEMA_SEMAMETAIMPL_H

#include "clang/AST/MetaSema.h"
#include "clang/Sema/Ownership.h"

namespace clang {

class Attr;
class AttributeCommonInfo;
class CallExpr;
class CXX26AnnotationAttr;
class Expr;
class MultiLevelTemplateArgumentList;
class Sema;

class MetaSemaImpl final : public MetaSema {
  Sema &S;

public:
  explicit MetaSemaImpl(Sema &S) : S(S) {}

  Sema &getSema() const { return S; }

  // General (SemaMetaCommon.cpp).
  Decl *currentAccessScope() override;
  bool lookupQualified(DeclContext *DC, DeclarationName Name,
                       SmallVectorImpl<NamedDecl *> &Results) override;
  bool requireCompleteType(SourceLocation Loc, QualType T) override;
  bool isStructuralType(SourceLocation Loc, QualType T) override;
  bool formStructuralValue(
      SourceLocation Loc, QualType T, APValue &V,
      llvm::function_ref<bool(const Expr *, APValue &)> Eval,
      llvm::function_ref<void(unsigned, QualType, StringRef, StringRef)> Err)
      override;
  void diagnoseAt(SourceLocation Loc, const PartialDiagnostic &PD) override;

  // G2 (SemaMetaPredicates.cpp).
  void deduceReturnType(SourceLocation Loc, FunctionDecl *FD) override;
  QualType knownTypeOfReadLocal(const ValueDecl *D) override;
  void noteSourceLocationOf(SourceLocation Loc) override;
  void ensureInstantiationOfExceptionSpec(SourceLocation Loc,
                                          FunctionDecl *FD) override;

  // G3 (SemaMetaMembers.cpp).
  bool ensureInstantiated(Decl *D, SourceRange Range) override;
  void ensureDeclarationOfImplicitMembers(CXXRecordDecl *RD) override;
  bool hasSatisfiedConstraints(FunctionDecl *FD) override;
  CXXRecordDecl *
  findInstantiationPattern(SourceLocation Loc,
                           ClassTemplateSpecializationDecl *Spec) override;

  // G4 (SemaMetaAccess.cpp).
  bool isAccessible(NamedDecl *Target, DeclContext *Ctx,
                    CXXRecordDecl *NamingCls) override;
  bool isAccessibleBase(QualType BaseTy, QualType DerivedTy,
                        const CXXBasePath &Path, DeclContext *Ctx,
                        SourceLocation AccessLoc) override;

  // G5 (SemaMetaTypes.cpp).
  std::optional<bool> evaluateTypeTrait(TypeTrait Kind,
                                        ArrayRef<QualType> Args,
                                        SourceLocation Loc) override;
  QualType transformType(UnaryTransformType::UTTKind Kind, QualType T,
                         SourceLocation Loc) override;

  // G6 (SemaMetaSubstitute.cpp).
  bool checkTemplateArgumentList(TemplateDecl *TD,
                                 SmallVectorImpl<TemplateArgument> &TArgs,
                                 bool SuppressDiagnostics,
                                 SourceLocation InstantiateLoc) override;
  QualType substitute(TypeAliasTemplateDecl *TD,
                      ArrayRef<TemplateArgument> TArgs,
                      SourceLocation InstantiateLoc) override;
  QualType substitute(BuiltinTemplateDecl *TD, ArrayRef<TemplateArgument> TArgs,
                      SourceLocation InstantiateLoc) override;
  QualType substitute(ClassTemplateDecl *TD,
                      ArrayRef<TemplateArgument> TArgs,
                      SourceLocation InstantiateLoc) override;
  FunctionDecl *substitute(FunctionTemplateDecl *TD,
                           ArrayRef<TemplateArgument> TArgs,
                           SourceLocation InstantiateLoc) override;
  VarDecl *substitute(VarTemplateDecl *TD, ArrayRef<TemplateArgument> TArgs,
                      SourceLocation InstantiateLoc) override;
  Expr *substitute(ConceptDecl *TD, ArrayRef<TemplateArgument> TArgs,
                   SourceLocation InstantiateLoc) override;

  // R5 (SemaMetaDefine.cpp).
  CXXRecordDecl *defineAggregate(CXXRecordDecl *IncompleteDecl,
                                 ArrayRef<const ReflectedDataMemberSpec *> MemberSpecs,
                                 Decl *ContainingDecl,
                                 SourceLocation DefinitionLoc) override;

  // R7 (SemaMetaAnnotations.cpp).
  Attr *annotate(Decl *TargetDecl, const APValue &Value, Decl *ContainingDecl,
                 SourceLocation DefinitionLoc) override;
  AttributeCommonInfo *synthesizeAnnotation(Expr *CE,
                                            SourceLocation Loc) override;

  // T7: token reflections (SemaMetaTokens.cpp).
  const TokenRecorder *getTokenRecorder() override;
  bool isOpenEntity(const Decl *D) override;
  const TokenSequence *getSetBody(const FunctionDecl *FD) override;
  const TokenSequence *getSetInitializer(const Decl *D) override;
  const TokenRecorder *getTranslationUnitTokens() override;

  bool substituteIntoSpecialization(QualType T, const CXXRecordDecl *Spec,
                                    bool Expand, SourceLocation Loc,
                                    SmallVectorImpl<QualType> &Out) override;
};

/// Checks a call of the metafunction builtin \p BuiltinID (called from
/// Sema::CheckBuiltinFunctionCall). Asks each group's checkMeta<Group>Call in
/// turn; a builtin no group claims needs no check beyond its prototype.
ExprResult checkMetaBuiltinCall(Sema &S, unsigned BuiltinID,
                                CallExpr *TheCall);

/// Per-group checks. Set \p Handled if \p BuiltinID belongs to the group;
/// return true on error (the Sema convention). A group can rewrite the call
/// (e.g. set the result type of a CustomTypeChecking builtin) in place.
#define META_GROUP(Name)                                                       \
  bool checkMeta##Name##Call(Sema &S, unsigned BuiltinID, CallExpr *TheCall,   \
                             bool &Handled);
#include "clang/AST/MetaGroups.def"

//===----------------------------------------------------------------------===//
// R7: annotations (built in SemaDeclAttr.cpp)
//===----------------------------------------------------------------------===//

/// Builds the C++26 annotation ([dcl.attr.annotation]) whose expression is
/// \p E, with the source information of \p CI. A value-dependent \p E is
/// kept for instantiation; otherwise its value (that of
/// std::meta::reflect_constant(E): E copied, of structural type, usable as a
/// template argument) is evaluated and stored in the attribute. Returns null
/// after a diagnostic.
CXX26AnnotationAttr *buildCXX26AnnotationAttr(Sema &S, Expr *E,
                                              const AttributeCommonInfo &CI);

/// Instantiates the annotation \p Annotation with \p TemplateArgs into
/// \p Out: its expression is substituted and the annotation built again
/// (buildCXX26AnnotationAttr), so every specialization has annotations of its
/// own. A pack expansion ([[=N...]]) yields one annotation per element. Used
/// for declarations and base-specifiers alike.
void substCXX26Annotation(Sema &S, const CXX26AnnotationAttr *Annotation,
                          const MultiLevelTemplateArgumentList &TemplateArgs,
                          SmallVectorImpl<const Attr *> &Out);

} // namespace clang

#endif // LLVM_CLANG_LIB_SEMA_SEMAMETAIMPL_H
