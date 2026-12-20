//===----- SemaReflection.h - Semantic analysis for C++26 reflection ------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
/// \file
/// This file declares semantic analysis for C++26 reflection (P2996 and the
/// papers built on it). The type-id form of '^^' stays in Sema
/// (Sema::BuildCXXReflectExpr(TypeSourceInfo *)).
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_SEMAREFLECTION_H
#define LLVM_CLANG_SEMA_SEMAREFLECTION_H

#include "clang/AST/Reflection.h"
#include "clang/AST/SpliceSpecifier.h"
#include "clang/Basic/SourceLocation.h"
#include "clang/Sema/Ownership.h"
#include "clang/Sema/SemaBase.h"

namespace clang {

struct ASTTemplateArgumentListInfo;
class CXX26AnnotationAttr;
class CXXScopeSpec;
class Expr;
class NamedDecl;
class NamespaceBaseDecl;
class CXXSpliceBaseExpr;
class SpliceSpecifier;
class TypeLocBuilder;
class UnqualifiedId;
class UnresolvedLookupExpr;
class TemplateArgumentListInfo;
class CXXConstructExpr;
class CXXConstructorDecl;

class SemaReflection : public SemaBase {
public:
  SemaReflection(Sema &S);

  // ===== Reflect-expressions ('^^') =====

  /// '^^' followed by a reflection-name or an id-expression ('^^x',
  /// '^^ns::f', '^^C', '^^T::m', '^^template X').
  ExprResult ActOnCXXReflectExpr(SourceLocation CaretCaretLoc,
                                 SourceLocation TemplateKWLoc,
                                 CXXScopeSpec &SS, UnqualifiedId &Id);

  /// '^^::'.
  ExprResult ActOnCXXReflectGlobalNamespace(SourceLocation CaretCaretLoc,
                                            SourceLocation ColonColonLoc);

  /// Whether \p USD comes from a using-declaration in the entity's own
  /// namespace (namespace std { using std::vector; }, the entity possibly in
  /// an inline namespace of it), which is how a module exports a name of its
  /// global module fragment. Such a using-declaration is transparent to ^^; one
  /// that brings a name into another namespace or a class is not
  /// ([expr.reflect]/5.1).
  static bool isSameNamespaceUsing(const UsingShadowDecl *USD);

  /// Checks the type-id operand \p TSI of '^^' and returns the type the
  /// reflect-expression designates: an alias template specialization with
  /// its arguments normalized, the type a transparent using-declaration
  /// names, else \p TSI itself. Returns null on error (diagnosed).
  TypeSourceInfo *CheckReflectedType(TypeSourceInfo *TSI);

  /// Builds a reflect-expression designating the entity that the declaration
  /// \p D (found by lookup, or the result of template instantiation)
  /// declares. Diagnoses declarations that cannot be reflected.
  /// \p IsReflectionName says whether the operand was written as a
  /// reflection-name (an identifier, possibly qualified, without template
  /// arguments), which matters for using-declarations and overload sets.
  ExprResult BuildCXXReflectExpr(SourceLocation CaretCaretLoc,
                                 SourceRange OperandRange, NamedDecl *D,
                                 bool IsReflectionName, bool IsQualified);

  /// Builds a reflect-expression of a template name.
  ExprResult BuildCXXReflectExpr(SourceLocation CaretCaretLoc,
                                 SourceRange OperandRange, TemplateName Name);

  /// Builds a reflect-expression whose operand is an id-expression: a
  /// DeclRefExpr, an UnresolvedLookupExpr naming one function or a template,
  /// or (in a template) a dependent id-expression kept until instantiation.
  ExprResult BuildCXXReflectExpr(SourceLocation CaretCaretLoc, Expr *E);

  // ===== Splices (SemaSplice.cpp) =====

  /// '[: Operand :]'. Returns null on error (diagnosed).
  SpliceSpecifier *ActOnSpliceSpecifier(SourceLocation LSpliceLoc,
                                        Expr *Operand,
                                        SourceLocation RSpliceLoc);
  /// '[: Operand :]<TemplateArgs>'.
  SpliceSpecifier *ActOnSpliceSpecifier(SourceLocation LSpliceLoc,
                                        Expr *Operand,
                                        SourceLocation RSpliceLoc,
                                        SourceLocation LAngleLoc,
                                        ASTTemplateArgsPtr TemplateArgs,
                                        SourceLocation RAngleLoc);
  /// Converts \p Operand to std::meta::info (unless it is dependent) and
  /// builds the splice-specifier. Returns null on error (diagnosed).
  SpliceSpecifier *
  BuildSpliceSpecifier(SourceLocation LSpliceLoc, Expr *Operand,
                       SourceLocation RSpliceLoc,
                       const ASTTemplateArgumentListInfo *TemplateArgs);

  /// Evaluates the operand of a non-dependent splice. Returns false after
  /// diagnosing if it is not a constant expression.
  bool evaluateSpliceOperand(const SpliceSpecifier *Splice,
                             ReflectionValue &Result);
  /// Whether the non-dependent splice \p Splice, written without template
  /// arguments, designates a function, variable or concept template, by a
  /// tentative evaluation of its operand (no diagnostics, no effects; the
  /// operand is evaluated again when the splice is built). A '<' after
  /// such a splice in an expression starts its template argument list
  /// although no 'template' precedes it (which is then diagnosed as missing,
  /// a warning in -Wmissing-template-keyword).
  bool isExpressionTemplateSplice(const SpliceSpecifier *Splice);

  /// A splice-expression ('[: r :]', 'template [: r :]<args>').
  /// \p AllowMemberReference: the splice is the operand of '&', so it may
  /// designate a non-static member. \p CallForm: what follows it.
  ExprResult ActOnCXXSpliceExpr(SourceLocation TemplateKWLoc,
                                SpliceSpecifier *Splice,
                                bool AllowMemberReference,
                                SpliceCallForm CallForm);
  /// Builds the expression a splice designates, or a CXXSpliceExpr if the
  /// splice is dependent.
  ExprResult BuildCXXSpliceExpr(SourceLocation TemplateKWLoc,
                                SpliceSpecifier *Splice,
                                bool AllowMemberReference,
                                SpliceCallForm CallForm);

  /// A class member access whose member is named by a splice
  /// ('obj.[: r :]', 'p->template [: r :]<args>').
  ExprResult ActOnMemberSpliceExpr(Expr *Base, SourceLocation OpLoc,
                                   bool IsArrow, SourceLocation TemplateKWLoc,
                                   SpliceSpecifier *Splice,
                                   SpliceCallForm CallForm);
  /// Builds the member access, or a CXXMemberSpliceExpr if the
  /// object expression or the splice is dependent.
  ExprResult BuildMemberSpliceExpr(Expr *Base, SourceLocation OpLoc,
                                   bool IsArrow, SourceLocation TemplateKWLoc,
                                   SpliceSpecifier *Splice,
                                   SpliceCallForm CallForm);

  // X5 constructor splices (-fsplice-ctor-dtor). A resolved splice of a
  // constructor or constructor template is a callee: its semantic form is an
  // UnresolvedLookupExpr of that one declaration (with the explicit template
  // arguments), which only the call consumes.

  /// The lookup expression of the constructor (template) designated by \p E
  /// if \p E is a resolved splice of one; null otherwise.
  static UnresolvedLookupExpr *getSplicedConstructor(const Expr *E);
  /// Whether the non-dependent splice \p Splice designates a constructor or
  /// constructor template (a tentative evaluation, as
  /// isExpressionTemplateSplice). False without -fsplice-ctor-dtor.
  bool designatesConstructor(const SpliceSpecifier *Splice);
  /// '[: c :](args)' or, for a callee followed by braces, '[: c :]{args}'
  /// (\p Args is then the one InitListExpr): a prvalue initialized by
  /// exactly that constructor. A dependent call while an argument is
  /// type-dependent.
  ExprResult BuildSplicedConstructorCall(Expr *Callee,
                                         SourceLocation LParenLoc,
                                         MultiExprArg Args,
                                         SourceLocation RParenLoc);
  /// The one rule of a constructor splice: the initialization of an object
  /// of type \p T (the class, or for 'new [: c :][n]' an array of it) by
  /// \p Ctor with \p ExplicitArgs as the only candidate, from \p Args
  /// ('()' when empty: value-initialization) or from the braced list
  /// \p Args[0] if \p ListInit (an empty list, or one for an aggregate,
  /// gives its elements as arguments). The result is a CXXConstructExpr
  /// marked isConstructorSpliced.
  ExprResult BuildSplicedConstruction(NamedDecl *Ctor,
                                      TemplateArgumentListInfo *ExplicitArgs,
                                      QualType T, SourceLocation Loc,
                                      SourceRange ParenOrBraceRange,
                                      MultiExprArg Args, bool ListInit);
  /// Rebuilds the marked construction \p E (template instantiation) with
  /// the constructor \p Ctor and the (unconverted) arguments \p Args.
  ExprResult RebuildSplicedConstruction(CXXConstructExpr *E,
                                        CXXConstructorDecl *Ctor,
                                        MultiExprArg Args);
  /// 'new [: c :](args)', 'new [: c :]{args}', 'new [: c :][n]' where the
  /// splice \p Splice designates a constructor: the object (each element) is
  /// initialized by that constructor. \p Initializer is the ParenListExpr or
  /// InitListExpr written, or null.
  ExprResult BuildSplicedConstructorNew(SourceRange Range, bool UseGlobal,
                                        SourceLocation PlacementLParen,
                                        MultiExprArg PlacementArgs,
                                        SourceLocation PlacementRParen,
                                        SpliceSpecifier *Splice,
                                        Expr *ArraySize, bool IsArray,
                                        Expr *Initializer);

  /// A type splice ('typename [: r :]', '[: r :]' where only a type can
  /// appear, 'typename [: r :]<args>'): the type with its source
  /// information. Returns an invalid result on error (diagnosed).
  TypeResult ActOnReflectionSpliceType(SourceLocation TypenameKWLoc,
                                       SpliceSpecifier *Splice);
  /// Builds the type of a type splice and pushes its source information onto
  /// \p TLB: a ReflectionSpliceType (dependent if the operand is), or for a
  /// class template without arguments the placeholder for class template
  /// argument deduction. Returns a null type on error (diagnosed).
  QualType BuildReflectionSpliceType(TypeLocBuilder &TLB,
                                     SourceLocation TypenameKWLoc,
                                     SpliceSpecifier *Splice);

  /// A splice-scope-specifier ('[: r :]::', 'template [: r :]<args>::'):
  /// extends the empty \p SS by the namespace, class or enumeration the
  /// splice designates (a dependent splice: by its dependent type). Returns
  /// true on error (diagnosed).
  bool ActOnSpliceScopeSpecifier(CXXScopeSpec &SS, SourceLocation TemplateKWLoc,
                                 SpliceSpecifier *Splice,
                                 SourceLocation ColonColonLoc);
  bool BuildSpliceScopeSpecifier(CXXScopeSpec &SS, SourceLocation TemplateKWLoc,
                                 SpliceSpecifier *Splice,
                                 SourceLocation ColonColonLoc);
  /// The namespace a splice designates in a namespace-alias-definition or a
  /// using-directive ([namespace.alias], [namespace.udir]); \p IsUsingDirective
  /// selects the diagnostics. Returns null on error (diagnosed).
  NamespaceBaseDecl *BuildSpliceNamespace(SpliceSpecifier *Splice,
                                          bool IsUsingDirective);
  /// An unparenthesized splice as a template argument: the template it
  /// designates, as a template template argument (a dependent splice or
  /// one designating anything else is diagnosed). Returns a null name on
  /// error (diagnosed).
  TemplateName BuildSpliceTemplateArgument(SpliceSpecifier *Splice);

  /// Whether the non-dependent \p Splice designates a template (a template
  /// argument made of an interpolated reflection).
  bool spliceDesignatesTemplate(SpliceSpecifier *Splice);

  /// A resolved splice node like \p E designating \p Semantic instead (for
  /// transformations of the semantic form, e.g. overload resolution).
  Expr *RebuildSplice(CXXSpliceBaseExpr *E, Expr *Semantic);

  /// Marks source where a splice is ill-formed although the language has
  /// splices (an attribute argument that names a declaration): while it is
  /// active, a splice-specifier the parser reads is diagnosed with \p PD,
  /// and canWriteSplice() is false.
  class SpliceProhibitedScope {
  public:
    SpliceProhibitedScope(SemaReflection &S, PartialDiagnostic PD)
        : S(S), PD(std::move(PD)), Prev(S.SpliceProhibition) {
      S.SpliceProhibition = &this->PD;
    }
    ~SpliceProhibitedScope() { S.SpliceProhibition = Prev; }
    SpliceProhibitedScope(const SpliceProhibitedScope &) = delete;
    SpliceProhibitedScope &operator=(const SpliceProhibitedScope &) = delete;

  private:
    SemaReflection &S;
    PartialDiagnostic PD;
    const PartialDiagnostic *Prev;
  };

  /// Whether a splice could be written where the parser is: the language
  /// has splices (C++; -freflection only enables their spelling, the
  /// semantic paths are the same) and no SpliceProhibitedScope is active.
  bool canWriteSplice() const;

  /// -fsplice-wrap-stress: a name expression the parser has built (an
  /// id-expression or a class member access) is wrapped in a synthetic
  /// splice node where a real splice could be written (canWriteSplice());
  /// otherwise \p E is returned unchanged. \p IsAddressOfOperand: the name
  /// is the operand of '&'.
  ExprResult ActOnSpliceWrapStress(ExprResult E,
                                   bool IsAddressOfOperand = false);

  /// The annotation [[=v]] whose value is the underlying constant that
  /// \p Constant (a Value or Object reflection, as reflect_constant makes)
  /// represents, at \p Loc (P3795R2: the annotations of define_aggregate;
  /// std::meta::annotate). Null if \p Constant is an object that is not a
  /// template parameter object.
  CXX26AnnotationAttr *BuildAnnotationOfConstant(ReflectionValue Constant,
                                                 SourceLocation Loc);

private:
  /// The diagnostic of the innermost active SpliceProhibitedScope.
  const PartialDiagnostic *SpliceProhibition = nullptr;

  /// Diagnoses a splice-specifier at \p Loc read inside a
  /// SpliceProhibitedScope; returns true if it did.
  bool diagnoseProhibitedSplice(SourceLocation Loc);

  /// The expression a non-dependent splice designates (the semantic form of
  /// its CXXSpliceExpr).
  ExprResult buildSpliceSemantic(SourceLocation TemplateKWLoc,
                                 SpliceSpecifier *Splice,
                                 bool AllowMemberReference,
                                 SpliceCallForm CallForm);
  /// The class member access a non-dependent member splice designates (the
  /// semantic form of its CXXMemberSpliceExpr).
  ExprResult buildMemberSpliceSemantic(Expr *Base, SourceLocation OpLoc,
                                       bool IsArrow,
                                       SourceLocation TemplateKWLoc,
                                       SpliceSpecifier *Splice,
                                       SpliceCallForm CallForm);

  ExprResult BuildCXXReflectExpr(SourceLocation CaretCaretLoc,
                                 UnresolvedLookupExpr *ULE);
};

} // namespace clang

#endif // LLVM_CLANG_SEMA_SEMAREFLECTION_H
