//===--- StmtTokenInjection.h - Token injection AST nodes -------*- C++ -*-===//
//
// Copyright 2026 Jump Trading LLC
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
/// \file
/// The statement and expression nodes of token injection
/// (clang/docs/TokenInjection.rst):
///
/// - InjectedTokensStmt, the placeholder left in a template for code that is
///   injected when the template is instantiated;
/// - InjectedTokensExpr, an expression of a template that is parsed from
///   tokens when the template is instantiated (a macro call that depends on
///   a template parameter);
/// - CXXTokenSequenceExpr, a token sequence literal ^^{ ... }.

///
/// CXXTokenSequenceExpr is adapted from brevzin/llvm-project, branch
/// compiler-explorer/barry, commit 954c3daea842,
/// clang/include/clang/AST/ExprCXX.h:5714-5802 (the parameter bindings and
/// the TokenSequenceData representation are not ported; the tokens are a
/// TokenSequence, and interpolations are marked by slot tokens).
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_STMTTOKENINJECTION_H
#define LLVM_CLANG_AST_STMTTOKENINJECTION_H

#include "clang/AST/Expr.h"
#include "clang/AST/Stmt.h"
#include "clang/AST/TemplateBase.h"
#include "clang/AST/TokenSequence.h"
#include "clang/Basic/SourceLocation.h"
#include "llvm/Support/TrailingObjects.h"

namespace clang {

class ASTContext;
class DeclContext;
class NamedDecl;

//===----------------------------------------------------------------------===//
// InjectedTokensStmt
//===----------------------------------------------------------------------===//

/// What the tokens of an InjectedTokensStmt are parsed as.
enum class InjectedTokensForm : unsigned {
  /// Statements spliced into the enclosing compound statement.
  Statements,
  /// Member declarations of the enclosing class.
  Members,
  /// Declarations of the enclosing namespace.
  NamespaceDecls,
  /// One expression, in place of the InjectedTokensExpr that owns the
  /// placeholder.
  Expression,
  /// Spec 3a.2 (-fexperimental-macro-support): the whole body of a function
  /// template or of a generic lambda's call operator (from '{', ':' or
  /// 'try'), kept as tokens and read for each specialization as template
  /// code with its arguments known. It is the only statement of the
  /// function's body.
  FunctionBody,
  /// A decorated block-scope declaration of a templated function (spec
  /// 12.4), other than a class: the generator is its declaration statement.
  /// An instantiation instantiates it, then runs its decorators on what it
  /// declares; tokens that replace it are parsed in its place, with the
  /// names visible before it (the bindings), and stand for it.
  Declaration,
};


/// What kind of name an InjectedTokensBinding makes visible to the injected
/// tokens.
enum class InjectedTokensBindingKind : unsigned {
  /// A template parameter of the pattern; at instantiation the name stands
  /// for the argument (a type alias, a non-type value, a template alias).
  TemplateParameter,
  /// A local variable, parameter or other local declaration of the pattern;
  /// at instantiation, its instantiated declaration.
  Local,
  /// A structured binding of the pattern.
  StructuredBinding,
};

/// A name visible where the placeholder was written, recorded so that the
/// tokens parsed at instantiation can find it in the rebuilt scope chain
/// (architecture.md 5.2, design A).
struct InjectedTokensBinding {
  NamedDecl *Decl;
  InjectedTokensBindingKind Kind;
};

/// One scope of the scope chain at the placeholder, outermost first. A frame
/// owns the next NumBindings bindings of the node.
struct InjectedTokensFrame {
  enum : unsigned {
    /// A template parameter scope.
    TemplateParams = 1u << 0,
    /// 'break' may appear in the injected statements.
    Break = 1u << 1,
    /// 'continue' may appear in the injected statements.
    Continue = 1u << 2,
    /// The frame is the body of a 'switch' ('case' labels may appear).
    Switch = 1u << 3,
  };
  unsigned NumBindings;
  unsigned Flags;
};

/// The placeholder for tokens that are injected when the enclosing template
/// is instantiated (architecture.md 5.3, spike S2 4.3). It occurs only in
/// dependent code; template instantiation replaces it by the declarations or
/// statements parsed from the tokens.
///
/// It holds the generator whose evaluation at instantiation produces the
/// tokens (a consteval block or a macro call, as written; may be null when
/// the tokens are fixed), fixed tokens (empty when the generator produces
/// them), the bindings and scope frames needed to parse the tokens as if
/// they were written at the placeholder, and the semantic context.
class InjectedTokensStmt final
    : public Stmt,
      private llvm::TrailingObjects<InjectedTokensStmt, InjectedTokensBinding,
                                    InjectedTokensFrame> {
  friend class ASTStmtReader;
  friend class ASTStmtWriter;
  friend TrailingObjects;

  InjectedTokensForm Form = InjectedTokensForm::Statements;
  /// Spec 3a.6: the kept code may leave out 'typename' and 'template' (the
  /// setting of the translation unit that defines it).
  bool RelaxedNames = false;
  unsigned NumBindings;
  unsigned NumFrames;
  Stmt *Generator = nullptr;
  const TokenSequence *Tokens = nullptr;
  DeclContext *Context = nullptr;
  SourceRange Range;
  uint64_t LookupMark = 0;

  InjectedTokensStmt(unsigned NumBindings, unsigned NumFrames)
      : Stmt(InjectedTokensStmtClass), NumBindings(NumBindings),
        NumFrames(NumFrames) {}

  size_t numTrailingObjects(OverloadToken<InjectedTokensBinding>) const {
    return NumBindings;
  }

public:
  /// \p Tokens may be null (no fixed tokens). The bindings of the frames
  /// must add up to \p Bindings.
  static InjectedTokensStmt *
  Create(const ASTContext &C, InjectedTokensForm Form, SourceRange Range,
         DeclContext *Context, Stmt *Generator, const TokenSequence *Tokens,
         ArrayRef<InjectedTokensBinding> Bindings,
         ArrayRef<InjectedTokensFrame> Frames, uint64_t LookupMark = 0);
  static InjectedTokensStmt *CreateEmpty(const ASTContext &C,
                                         unsigned NumBindings,
                                         unsigned NumFrames);

  InjectedTokensForm getForm() const { return Form; }
  bool hasRelaxedNames() const { return RelaxedNames; }
  void setRelaxedNames(bool R) { RelaxedNames = R; }
  static StringRef getFormName(InjectedTokensForm F);
  static StringRef getBindingKindName(InjectedTokensBindingKind K);

  /// The consteval block or macro call that produces the tokens, or null.
  Stmt *getGenerator() { return Generator; }
  const Stmt *getGenerator() const { return Generator; }

  /// The fixed tokens (never null; empty when the generator produces them).
  const TokenSequence *getTokens() const { return Tokens; }

  /// The semantic context the tokens are parsed in.
  DeclContext *getContext() const { return Context; }

  /// The point as of which the tokens look up names at namespace scope
  /// (InjectionSite::LookupMark); 0 for none.
  uint64_t getLookupMark() const { return LookupMark; }

  ArrayRef<InjectedTokensBinding> getBindings() const {
    return getTrailingObjects<InjectedTokensBinding>(NumBindings);
  }
  ArrayRef<InjectedTokensFrame> getFrames() const {
    return getTrailingObjects<InjectedTokensFrame>(NumFrames);
  }

  SourceLocation getBeginLoc() const LLVM_READONLY { return Range.getBegin(); }
  SourceLocation getEndLoc() const LLVM_READONLY { return Range.getEnd(); }

  child_range children() {
    return child_range(&Generator, &Generator + (Generator ? 1 : 0));
  }
  const_child_range children() const {
    return const_child_range(&Generator, &Generator + (Generator ? 1 : 0));
  }

  static bool classof(const Stmt *T) {
    return T->getStmtClass() == InjectedTokensStmtClass;
  }
};

//===----------------------------------------------------------------------===//
// InjectedTokensExpr
//===----------------------------------------------------------------------===//

/// The call that an InjectedTokensExpr stands for, as written: what its
/// mangling and its equivalence need (GCC "Stable mangling of waiting macro
/// calls").
struct InjectedTokensCall {
  /// The name of the macro; null for a call the mangling does not describe
  /// (a spliced macro).
  const IdentifierInfo *Name = nullptr;
  /// The qualifier of the name as written (C::m!, ns::m!).
  NestedNameSpecifier Qualifier = std::nullopt;
  /// obj.m!(...) or obj->m!(...): the first operand is the object.
  bool HasReceiver = false;
  bool IsArrow = false;
  /// The template arguments written after the name (m<T>!), or null.
  const ASTTemplateArgumentListInfo *TemplateArgs = nullptr;
  /// The arguments as written, if they are not parsed (a raw-token macro, a
  /// call that waits before its arguments are parsed); null if the operands
  /// after the object are the parsed arguments of an expression macro.
  const TokenSequence *RawArgs = nullptr;
};

/// An expression of a template that waits for its instantiation as tokens:
/// a macro call that depends on a template parameter outside of a deferred
/// region (GCC "Macros in templates round 3", rule R1: such a call waits as
/// one expression). The placeholder (form Expression, fixed tokens: the call
/// as written) holds the tokens and the names visible at the call;
/// template instantiation parses the tokens as one expression there and
/// replaces the node by the result. The node is type- and value-dependent.
class InjectedTokensExpr final
    : public Expr,
      private llvm::TrailingObjects<InjectedTokensExpr, Stmt *> {
  friend class ASTStmtReader;
  friend class ASTStmtWriter;
  friend TrailingObjects;

  /// The trailing objects: the placeholder, then the operands.
  unsigned NumOperands;
  InjectedTokensCall Call;

  InjectedTokensExpr(QualType Ty, unsigned NumOperands)
      : Expr(InjectedTokensExprClass, Ty, VK_PRValue, OK_Ordinary),
        NumOperands(NumOperands) {}
  InjectedTokensExpr(EmptyShell Empty, unsigned NumOperands)
      : Expr(InjectedTokensExprClass, Empty), NumOperands(NumOperands) {}

public:
  /// \p Placeholder has the form InjectedTokensForm::Expression.
  /// \p Operands: the operands of the call as parsed in the template (its
  /// receiver, the arguments of an expression macro). They are not used at
  /// the instantiation (the tokens are parsed again); they make the
  /// expression name the packs they name, so that it can be the pattern of
  /// a pack expansion.
  /// \p Call: the call as written.
  static InjectedTokensExpr *Create(const ASTContext &C,
                                    InjectedTokensStmt *Placeholder,
                                    ArrayRef<Expr *> Operands,
                                    const InjectedTokensCall &Call);
  static InjectedTokensExpr *CreateEmpty(const ASTContext &C,
                                         unsigned NumOperands);

  InjectedTokensStmt *getPlaceholder() const {
    return cast<InjectedTokensStmt>(getTrailingObjects()[0]);
  }
  unsigned getNumOperands() const { return NumOperands; }
  const InjectedTokensCall &getCall() const { return Call; }
  ArrayRef<Expr *> getOperands() const {
    return {reinterpret_cast<Expr *const *>(getTrailingObjects() + 1),
            NumOperands};
  }

  SourceLocation getBeginLoc() const LLVM_READONLY {
    return getPlaceholder()->getBeginLoc();
  }
  SourceLocation getEndLoc() const LLVM_READONLY {
    return getPlaceholder()->getEndLoc();
  }

  child_range children() {
    Stmt **Begin = getTrailingObjects();
    return child_range(Begin, Begin + 1 + NumOperands);
  }
  const_child_range children() const {
    Stmt *const *Begin = getTrailingObjects();
    return const_child_range(Begin, Begin + 1 + NumOperands);
  }

  static bool classof(const Stmt *T) {
    return T->getStmtClass() == InjectedTokensExprClass;
  }
};

//===----------------------------------------------------------------------===//
// CXXTokenSequenceExpr
//===----------------------------------------------------------------------===//


/// A token sequence literal ^^{ tokens }.
///
/// The tokens are those written between the braces. Each interpolation
/// (\(e), $name, ${e}) is one slot token in the sequence: an
/// annot_primary_expr token without an annotation value (isInterpolationSlot);
/// the I-th slot stands for the I-th interpolation expression, which are the
/// children of the node. Evaluating the literal builds a new sequence with
/// the interpolated values substituted (T1).
class CXXTokenSequenceExpr final
    : public Expr,
      private llvm::TrailingObjects<CXXTokenSequenceExpr, Stmt *> {
  friend class ASTStmtReader;
  friend class ASTStmtWriter;
  friend TrailingObjects;

  const TokenSequence *Tokens = nullptr;
  unsigned NumInterpolations;
  /// The location of '^^'.
  SourceLocation OperatorLoc;
  /// The braces.
  SourceRange BraceRange;

  CXXTokenSequenceExpr(QualType Ty, unsigned NumInterpolations)
      : Expr(CXXTokenSequenceExprClass, Ty, VK_PRValue, OK_Ordinary),
        NumInterpolations(NumInterpolations) {}
  CXXTokenSequenceExpr(EmptyShell Empty, unsigned NumInterpolations)
      : Expr(CXXTokenSequenceExprClass, Empty),
        NumInterpolations(NumInterpolations) {}

public:
  /// \p Ty is the type of the literal (std::meta::token_sequence). The slot
  /// tokens of \p Tokens must match \p Interpolations in number.
  static CXXTokenSequenceExpr *Create(const ASTContext &C, QualType Ty,
                                      SourceLocation OperatorLoc,
                                      SourceRange BraceRange,
                                      const TokenSequence *Tokens,
                                      ArrayRef<Expr *> Interpolations);
  static CXXTokenSequenceExpr *CreateEmpty(const ASTContext &C,
                                           unsigned NumInterpolations);

  /// Whether \p Tok stands for an interpolation in the tokens of a literal.
  static bool isInterpolationSlot(const Token &Tok) {
    return Tok.is(tok::annot_primary_expr) && !Tok.getAnnotationValue();
  }
  /// A slot token at \p Loc.
  static Token makeInterpolationSlot(SourceLocation Loc);

  /// The tokens as written, with slot tokens (never null).
  const TokenSequence *getTokens() const { return Tokens; }

  unsigned getNumInterpolations() const { return NumInterpolations; }
  Expr *getInterpolation(unsigned I) const {
    assert(I < NumInterpolations && "interpolation index out of range");
    return cast_or_null<Expr>(getTrailingObjects()[I]);
  }

  SourceLocation getOperatorLoc() const { return OperatorLoc; }
  SourceRange getBraceRange() const { return BraceRange; }

  SourceLocation getBeginLoc() const LLVM_READONLY { return OperatorLoc; }
  SourceLocation getEndLoc() const LLVM_READONLY { return BraceRange.getEnd(); }

  child_range children() {
    Stmt **Begin = getTrailingObjects();
    return child_range(Begin, Begin + NumInterpolations);
  }
  const_child_range children() const {
    Stmt *const *Begin = getTrailingObjects();
    return const_child_range(Begin, Begin + NumInterpolations);
  }

  static bool classof(const Stmt *T) {
    return T->getStmtClass() == CXXTokenSequenceExprClass;
  }
};

} // namespace clang

#endif // LLVM_CLANG_AST_STMTTOKENINJECTION_H
