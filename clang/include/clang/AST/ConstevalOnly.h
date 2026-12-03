//===--- ConstevalOnly.h - P4101 consteval-only values ----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The value model of consteval-only values (P4101R1 [expr.const.const],
// C++26):
//
//   A consteval-only value is a reflection value that is not the null
//   reflection value, or a pointer or pointer-to-member that points to an
//   immediate function or to or past the end of an immediate object.
//
//   An object is an immediate object if its complete object has a constituent
//   value that is consteval-only, or a constituent reference that refers to an
//   immediate object or immediate function.
//
// This file is the one walk over an evaluated value that finds those
// constituents. Every client (immediate variables, the escalation of
// expressions, the token-injection layer looking for token sequences in a
// value that leaves an evaluation) calls visitConstevalOnlyConstituents or one
// of its wrappers instead of walking APValues itself. The kinds of
// constituents are the enum below; a new kind of value is one case in the
// exhaustive switch in ConstevalOnly.cpp.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_CONSTEVALONLY_H
#define LLVM_CLANG_AST_CONSTEVALONLY_H

#include "clang/AST/APValue.h"
#include "clang/AST/Type.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/STLFunctionalExtras.h"

namespace clang {

class ASTContext;
class Decl;
class ValueDecl;
class VarDecl;

/// What makes a constituent consteval-only. The order is that of the %select
/// in note_consteval_only_constituent (DiagnosticMetaKinds.td).
enum class ConstevalOnlyKind : unsigned {
  /// A reflection value that is not the null reflection (of any reflection
  /// kind, token sequences included).
  Reflection,
  /// A pointer or pointer-to-member to an immediate function.
  FunctionPointer,
  /// A pointer to (or past the end of) an immediate object or a subobject of
  /// one.
  ObjectPointer,
  /// A reference to an immediate function.
  FunctionReference,
  /// A reference to an immediate object or a subobject of one.
  ObjectReference,
};

/// One step of the subobject path from the walked value to a constituent: a
/// base class (Decl is its CXXRecordDecl), a field (a FieldDecl), or an array
/// element (Decl is null; Index is the element). Decl is also null for bases
/// and fields when the walk was not given a type.
struct ConstevalOnlyPathEntry {
  const Decl *D = nullptr;
  uint64_t Index = 0;
};

/// A consteval-only constituent found by the walk.
struct ConstevalOnlyConstituent {
  ConstevalOnlyKind Kind;
  /// The constituent value (a Reflection, LValue or MemberPointer APValue).
  const APValue *Value;
  /// Its type; null if the walk was not given a type.
  QualType Type;
  /// The immediate function, or the declaration of the immediate object's
  /// complete object (a variable or template parameter object); null for a
  /// reflection and for a temporary.
  const ValueDecl *Entity;
  /// The subobject path from the walked value to the constituent.
  ArrayRef<ConstevalOnlyPathEntry> Path;
};

/// Called for each consteval-only constituent, in subobject order; returns
/// false to stop the walk.
using ConstevalOnlyVisitor =
    llvm::function_ref<bool(const ConstevalOnlyConstituent &)>;

/// Visits each consteval-only constituent of \p V, the value of an object of
/// type \p T (or of a reference of type \p T). \p T may be null; then the
/// constituents carry no types and the path no declarations, and an LValue is
/// classified as a pointer. The walk descends into arrays, classes and unions;
/// it does not follow pointers and references but classifies their targets
/// (isImmediateObject). Returns false if \p Visit stopped the walk.
bool visitConstevalOnlyConstituents(const ASTContext &Ctx, const APValue &V,
                                    QualType T, ConstevalOnlyVisitor Visit);

/// Whether \p V (of type \p T, which may be null) has a consteval-only
/// constituent: for a scalar, whether it is a consteval-only value; for an
/// object, whether it is an immediate object; for a reference, whether it
/// refers to an immediate object or function.
bool hasConstevalOnlyConstituent(const ASTContext &Ctx, const APValue &V,
                                 QualType T);

/// The first consteval-only constituent of \p V, if any. \p PathStorage keeps
/// the path the result refers to.
std::optional<ConstevalOnlyConstituent> findConstevalOnlyConstituent(
    const ASTContext &Ctx, const APValue &V, QualType T,
    SmallVectorImpl<ConstevalOnlyPathEntry> &PathStorage);

/// Whether the complete object designated by the lvalue base \p B is an
/// immediate object: a variable (isImmediateVariable), a template parameter
/// object or a lifetime-extended temporary whose value has a consteval-only
/// constituent. Functions, string literals, typeid objects and dynamic
/// allocations are not.
bool isImmediateObject(const ASTContext &Ctx, APValue::LValueBase B);

/// Whether \p VD is an immediate variable: it declares or refers to an
/// immediate object (its evaluated value has a consteval-only constituent).
/// A variable whose value is not known (not evaluated, value-dependent, not
/// usable in constant expressions and without constant initialization) is
/// not. Usable-in-constant-expressions variables are evaluated on demand.
/// The result is cached in the variable's EvaluatedStmt.
bool isImmediateVariable(const ASTContext &Ctx, const VarDecl *VD);

/// Prints \p Path as a subobject designator relative to the walked value
/// ("r", "[2].r", "Base::m", "[1][0]").
void printConstevalOnlyPath(raw_ostream &OS,
                            ArrayRef<ConstevalOnlyPathEntry> Path);

} // namespace clang

#endif // LLVM_CLANG_AST_CONSTEVALONLY_H
