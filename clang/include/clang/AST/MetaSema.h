//===--- MetaSema.h - Sema services for reflection metafunctions -*- C++ -*-===//
//
// Copyright 2024 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  This file defines MetaSema, the services of semantic analysis that the C++26
//  reflection metafunctions need during constant evaluation (access checking,
//  template substitution, completion and instantiation of entities, type
//  traits, class synthesis, ...). It is reached through the evaluation's
//  SemaProxy (SemaProxy::getMetaSema()) and implemented in Sema
//  (lib/Sema/SemaMetaImpl.h, one SemaMeta<Group>.cpp per metafunction group).
//
//  The interface is adapted from MetaActions in bloomberg/clang-p2996, branch p2996, commit 562409c7942,
//  clang/include/clang/AST/MetaActions.h: renamed methods, without the
//  reflect_invoke and define_enum services, plus type traits, type
//  transformations, lookup, completion and diagnostics at a location.
//
//  Every method a group needs is declared here, in that group's section. A
//  group that needs a new method appends it to its own section.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_METASEMA_H
#define LLVM_CLANG_AST_METASEMA_H

#include "clang/AST/Reflection.h"
#include "clang/AST/TemplateBase.h"
#include "clang/AST/Type.h"
#include "clang/Basic/SourceLocation.h"
#include "clang/Basic/BuiltinTraits.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/SmallVector.h"
#include <optional>

namespace clang {

class APValue;
class Attr;
class AttributeCommonInfo;
class ClassTemplateDecl;
class ClassTemplateSpecializationDecl;
class ConceptDecl;
class CXXBasePath;
class CXXRecordDecl;
class Decl;
class DeclContext;
class DeclarationName;
class Expr;
class FunctionDecl;
class TokenSequence;
class FunctionTemplateDecl;
class NamedDecl;
class PartialDiagnostic;
class ReflectedDataMemberSpec;
class TemplateDecl;
class TokenRecorder;
class TypeAliasTemplateDecl;
class VarDecl;
class VarTemplateDecl;

/// The services of semantic analysis available to the reflection
/// metafunctions during a language-mandated constant evaluation.
class MetaSema {
public:
  virtual ~MetaSema();

  //===--------------------------------------------------------------------===//
  // General (R0)
  //===--------------------------------------------------------------------===//

  /// The declaration whose scope the evaluation happens in (the point of
  /// evaluation): the function, class, namespace or translation unit whose
  /// body contains the manifestly constant-evaluated expression. Used for
  /// std::meta::access_context::current() and for injection-point rules.
  virtual Decl *currentAccessScope() = 0;

  /// Qualified name lookup of \p Name in \p DC, as by Sema::LookupQualifiedName
  /// (ordinary names). Returns false if nothing was found.
  virtual bool lookupQualified(DeclContext *DC, DeclarationName Name,
                               SmallVectorImpl<NamedDecl *> &Results) = 0;

  /// Requires \p T to be complete at \p Loc, instantiating it if it is a
  /// class template specialization. Returns false (without diagnosing) if the
  /// type cannot be completed.
  virtual bool requireCompleteType(SourceLocation Loc, QualType T) = 0;

  /// Emits \p PD at \p Loc as a diagnostic of the program (not as a note of
  /// the evaluation).
  virtual void diagnoseAt(SourceLocation Loc, const PartialDiagnostic &PD) = 0;

  //===--------------------------------------------------------------------===//
  // G2: predicates
  //===--------------------------------------------------------------------===//

  /// Ensures instantiation of the exception specification of \p FD.
  virtual void ensureInstantiationOfExceptionSpec(SourceLocation Loc,
                                                  FunctionDecl *FD) = 0;

  /// Deduces the placeholder return type of \p FD from its definition,
  /// instantiating it if needed, as a use of the function would. Leaves the
  /// type undeduced (no diagnostic) when there is no definition.
  virtual void deduceReturnType(SourceLocation Loc, FunctionDecl *FD) = 0;

  //===--------------------------------------------------------------------===//
  // G3: members, scopes and templates
  //===--------------------------------------------------------------------===//

  /// If \p D is a template specialization, ensures that it is instantiated.
  /// Returns false if \p D could not be instantiated (e.g., failed
  /// constraints).
  virtual bool ensureInstantiated(Decl *D, SourceRange Range) = 0;

  /// Ensures that the implicit members of \p RD have been declared.
  virtual void ensureDeclarationOfImplicitMembers(CXXRecordDecl *RD) = 0;

  /// Returns true if the constraints of \p FD are satisfied.
  virtual bool hasSatisfiedConstraints(FunctionDecl *FD) = 0;

  /// The definition the class template specialization \p Spec would be
  /// instantiated from now (the most specialized matching partial
  /// specialization, else the primary template), without instantiating it;
  /// null for an explicit specialization.
  virtual CXXRecordDecl *
  findInstantiationPattern(SourceLocation Loc,
                           ClassTemplateSpecializationDecl *Spec) = 0;

  //===--------------------------------------------------------------------===//
  // G4: access
  //===--------------------------------------------------------------------===//

  /// Returns whether \p Target, named in \p NamingCls, is accessible from
  /// \p Ctx.
  virtual bool isAccessible(NamedDecl *Target, DeclContext *Ctx,
                            CXXRecordDecl *NamingCls) = 0;

  /// Returns whether the base class \p BaseTy of \p DerivedTy reached along
  /// \p Path is accessible from \p Ctx.
  virtual bool isAccessibleBase(QualType BaseTy, QualType DerivedTy,
                                const CXXBasePath &Path, DeclContext *Ctx,
                                SourceLocation AccessLoc) = 0;

  //===--------------------------------------------------------------------===//
  // G5: types, traits and layout
  //===--------------------------------------------------------------------===//

  /// Evaluates the type trait \p Kind on \p Args, as for the corresponding
  /// __is_* / __has_* builtin. Returns std::nullopt if the trait cannot be
  /// evaluated on these types (e.g., an incomplete type where a complete one
  /// is required).
  virtual std::optional<bool> evaluateTypeTrait(TypeTrait Kind,
                                                ArrayRef<QualType> Args,
                                                SourceLocation Loc) = 0;

  /// Applies the type transformation \p Kind (e.g., __remove_cv, __decay) to
  /// \p T. Returns a null type if the transformation is ill-formed.
  virtual QualType transformType(UnaryTransformType::UTTKind Kind, QualType T,
                                 SourceLocation Loc) = 0;

  //===--------------------------------------------------------------------===//
  // G6: substitution
  //===--------------------------------------------------------------------===//

  /// Returns true if \p TArgs are valid template arguments for \p TD, and
  /// replaces them with the converted (canonical) arguments. Errors in the
  /// immediate context are not diagnosed if \p SuppressDiagnostics.
  virtual bool checkTemplateArgumentList(TemplateDecl *TD,
                                         SmallVectorImpl<TemplateArgument> &TArgs,
                                         bool SuppressDiagnostics,
                                         SourceLocation InstantiateLoc) = 0;

  /// Forms the specialization 'TD<TArgs...>' from the converted arguments of
  /// checkTemplateArgumentList: the type of a class or alias template
  /// specialization (without instantiating it), the declaration of a function
  /// or variable template specialization, the concept-id of a concept.
  /// Returns null if the substitution fails; errors in its immediate context
  /// are not diagnosed (they make the template-id invalid, as for
  /// std::meta::can_substitute).
  virtual QualType substitute(TypeAliasTemplateDecl *TD,
                              ArrayRef<TemplateArgument> TArgs,
                              SourceLocation InstantiateLoc) = 0;
  virtual QualType substitute(ClassTemplateDecl *TD,
                              ArrayRef<TemplateArgument> TArgs,
                              SourceLocation InstantiateLoc) = 0;
  virtual FunctionDecl *substitute(FunctionTemplateDecl *TD,
                                   ArrayRef<TemplateArgument> TArgs,
                                   SourceLocation InstantiateLoc) = 0;
  virtual VarDecl *substitute(VarTemplateDecl *TD,
                              ArrayRef<TemplateArgument> TArgs,
                              SourceLocation InstantiateLoc) = 0;
  virtual Expr *substitute(ConceptDecl *TD, ArrayRef<TemplateArgument> TArgs,
                           SourceLocation InstantiateLoc) = 0;

  //===--------------------------------------------------------------------===//
  // R5: class synthesis (define_aggregate)
  //===--------------------------------------------------------------------===//

  /// Completes \p IncompleteDecl with the data members \p MemberSpecs.
  /// \p ContainingDecl is the consteval block the request comes from.
  virtual CXXRecordDecl *
  defineAggregate(CXXRecordDecl *IncompleteDecl,
                  ArrayRef<const ReflectedDataMemberSpec *> MemberSpecs,
                  Decl *ContainingDecl, SourceLocation DefinitionLoc) = 0;

  //===--------------------------------------------------------------------===//
  // R7: annotations
  //===--------------------------------------------------------------------===//

  /// Appertains the annotation \p Value to \p TargetDecl. Returns the new
  /// annotation attribute, or null on error.
  virtual Attr *annotate(Decl *TargetDecl, const APValue &Value,
                         Decl *ContainingDecl,
                         SourceLocation DefinitionLoc) = 0;

  /// Builds the attribute information of an annotation whose value is given
  /// by \p CE.
  virtual AttributeCommonInfo *synthesizeAnnotation(Expr *CE,
                                                    SourceLocation Loc) = 0;

  //===--------------------------------------------------------------------===//
  // T7: token reflections (-ftoken-reflections)
  //===--------------------------------------------------------------------===//

  /// The tokens of the translation unit and the ranges of the parts the
  /// parser cached (clang/AST/TokenRecorder.h); null without
  /// -ftoken-reflections.
  virtual const TokenRecorder *getTokenRecorder() = 0;

  /// std::meta::is_open: whether the entity \p D declares may still be
  /// changed by its own decorators (SemaDecorator::isOpen).
  virtual bool isOpenEntity(const Decl *D) = 0;

  /// The body std::meta::set_body gave to \p FD, or null.
  virtual const TokenSequence *getSetBody(const FunctionDecl *FD) = 0;

  /// The initializer std::meta::set_initializer gave to the variable, data
  /// member or function parameter \p D (an empty sequence: removed), or null.
  virtual const TokenSequence *getSetInitializer(const Decl *D) = 0;

  /// The same buffer for what is not a token reflection: the tokens of the
  /// translation unit after preprocessing, kept under -ftoken-injection
  /// (std::meta::source_text_of of tokens that went through the
  /// preprocessor, as the GCC implementation's main token buffer). Null
  /// without token injection.
  virtual const TokenRecorder *getTranslationUnitTokens() = 0;

  /// Substitutes the template arguments of the class \p Spec (a class
  /// template specialization, or a member class of one) into \p T, a type
  /// written in the definition \p Spec is instantiated from, and appends the
  /// result to \p Out. If \p Expand, \p T is the pattern of a pack expansion
  /// and each element of the expansion is appended. Returns false, without a
  /// diagnostic, if the substitution fails.
  virtual bool substituteIntoSpecialization(QualType T,
                                            const CXXRecordDecl *Spec,
                                            bool Expand, SourceLocation Loc,
                                            SmallVectorImpl<QualType> &Out) = 0;

  //===--------------------------------------------------------------------===//
  // NAT-INVOKE: calls built from reflections
  //===--------------------------------------------------------------------===//

  /// One argument of buildInvocation.
  struct InvokeArgument {
    enum Kind {
      /// E: an expression of the program (a constant, a string literal, an
      /// access context; for the compile-time invoke an object of the
      /// evaluation).
      Expression,
      /// R: the reflection, or the value it reflects (see buildInvocation).
      Reflection,
      /// Rs: an array of reflections (a compound literal info[N], a range of
      /// info).
      ReflectionArray,
    };
    Kind K = Expression;
    Expr *E = nullptr;
    ReflectionValue R;
    ArrayRef<ReflectionValue> Rs;
  };

  /// Why buildInvocation failed.
  struct InvokeFailure {
    enum Kind {
      /// No candidate is viable (deduction or conversion failed).
      NoMatch,
      /// The reflection argument Arg had to be passed as a value, and it is
      /// not one of a value, object, variable or enumerator.
      NotAValue,
    };
    Kind K = NoMatch;
    unsigned Arg = 0;
  };

  /// Builds the call of the overload set \p Callees (functions, static member
  /// functions, function templates and their specializations) with \p Args
  /// at \p Loc as written in source: overload resolution, deduction and
  /// conversions, failures without diagnostics; an immediate invocation is
  /// not evaluated (the caller evaluates the call). A Reflection argument at
  /// position I is the reflection if every candidate with a parameter I has
  /// type std::meta::info there (references and cv removed), the value it
  /// reflects ([: r :]) if every one has another non-dependent type, and
  /// otherwise (a dependent type, a pack, the ellipsis, candidates that
  /// disagree) the value for a value or object reflection and the reflection
  /// for any other: the GCC implementation's rule. If a callee is an implicit
  /// object member function, the first argument (an Expression) is the object
  /// and the others are the arguments of the call (object.f(args...)).
  /// Null after a failure.
  virtual Expr *buildInvocation(ArrayRef<NamedDecl *> Callees,
                                ArrayRef<InvokeArgument> Args,
                                SourceLocation Loc,
                                InvokeFailure &Failure) = 0;
};

} // namespace clang

#endif // LLVM_CLANG_AST_METASEMA_H
