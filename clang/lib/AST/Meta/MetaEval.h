//===--- MetaEval.h - Evaluator-independent metafunction core ---*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The core of the metafunction builtins (__builtin_meta_*), written once for
// both constant evaluators. Each evaluator has one adapter (the classic one in
// ExprConstant.cpp, the bytecode one in ByteCode/InterpBuiltinMeta.cpp) that
//
//   1. evaluates the arguments of the call into MetaArgs (prvalues to their
//      values, glvalues to an LValue APValue designating the object),
//   2. wraps the evaluation in a MetaContext and calls meta::evaluate,
//   3. converts the APValue result back into its own representation.
//
// meta::evaluate asks the groups listed in clang/AST/MetaGroups.def in turn
// (evaluateMeta<Group>, one file Meta<Group>.cpp each).
//
// Calling convention of the builtins (c++26-milestone.md section 5.2):
//   - info, bool, integers, enums: passed and returned directly;
//   - strings and arrays as arguments: (const T *, size_t), read through
//     MetaContext::readElement / readArray / readString;
//   - string results: const char * (or const char8_t *) to a static
//     NUL-terminated string object (makeStaticString);
//   - vector<info> results: iteration primitives (begin/next, count/ith);
//   - class arguments: decomposed into scalars and infos by <meta>;
//   - type-generic builtins: CustomTypeChecking, a dummy 'static_cast<T *>(
//     nullptr)' argument carries T; lvalue arguments arrive as LValues;
//   - errors: only through MetaContext::fail.
//
// This header is append-only: a group adds its shared helpers in its own
// marked section at the end.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LIB_AST_META_METAEVAL_H
#define LLVM_CLANG_LIB_AST_META_METAEVAL_H

#include "clang/AST/APValue.h"
#include "clang/AST/OptionalDiagnostic.h"
#include "clang/AST/Reflection.h"
#include "clang/Basic/DiagnosticMeta.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/SmallVector.h"
#include <string>

namespace clang {

class ASTContext;
class CallExpr;
class Expr;
class LangOptions;
class MetaSema;
class SemaProxy;

namespace interp {
class State;
} // namespace interp

namespace meta {

/// One evaluated argument of a metafunction builtin call.
class MetaArg {
  const Expr *E;
  APValue Value;

public:
  MetaArg(const Expr *E, APValue Value) : E(E), Value(std::move(Value)) {}

  /// The argument expression (for its type and location).
  const Expr *getExpr() const { return E; }
  QualType getType() const;
  bool isGLValue() const;

  /// For a prvalue, its value; for a glvalue, an LValue designating the
  /// object (as the classic evaluator represents pointers).
  const APValue &getValue() const { return Value; }

  bool getBool() const { return Value.getInt().getBoolValue(); }
  const llvm::APSInt &getInt() const { return Value.getInt(); }

  /// The reflection a std::meta::info argument holds.
  ReflectionValue getReflection() const { return Value.getReflection(); }
};

enum class EvaluatorKind { Classic, Bytecode };

/// The evaluation a metafunction runs in: the call, the evaluator's state
/// (diagnostics, Sema proxy), and the evaluator-specific services (reading
/// through pointer arguments).
class MetaContext {
  interp::State &S;
  const CallExpr *Call;
  unsigned BuiltinID;
  EvaluatorKind Kind;

protected:
  MetaContext(interp::State &S, const CallExpr *Call, unsigned BuiltinID,
              EvaluatorKind Kind)
      : S(S), Call(Call), BuiltinID(BuiltinID), Kind(Kind) {}

public:
  virtual ~MetaContext();

  ASTContext &getASTContext() const;
  const LangOptions &getLangOpts() const;
  const CallExpr *getCall() const { return Call; }
  unsigned getBuiltinID() const { return BuiltinID; }
  EvaluatorKind getEvaluatorKind() const { return Kind; }
  /// The name of the builtin, quoted, for diagnostics.
  std::string getBuiltinName() const;
  /// The type of the call (the result type of the metafunction).
  QualType getResultType() const;
  SourceLocation getLoc() const;

  /// The Sema proxy of this evaluation; null if the evaluation is not
  /// language-mandated (folding, warnings, tooling).
  SemaProxy *getSemaProxy() const;
  /// The Sema services for metafunctions; null if there are none.
  MetaSema *getMetaSema() const;
  /// Like getMetaSema(), but fails the evaluation with "requires semantic
  /// analysis" if there are none.
  MetaSema *requireMetaSema();

  /// The error funnel: every error of a metafunction is reported through
  /// fail(), after which the metafunction returns false. Today the error is a
  /// note explaining why the call is not a constant expression. P3560
  /// (std::meta::exception, R10) turns it into a thrown exception: fail()
  /// then records the exception and the adapters throw it when the core
  /// returns false.
  OptionalDiagnostic fail(unsigned DiagID);
  /// fail(note_meta_not_implemented) << this builtin.
  bool failNotImplemented();
  /// fail(note_meta_unsupported_by_evaluator) << this builtin.
  bool failUnsupported();

  /// Reads the element \p Index (relative to the pointer) of the array that
  /// pointer argument \p ArgNo points into, as a prvalue of the pointee type.
  /// Fails the evaluation (with a note) if the element cannot be read.
  virtual bool readElement(unsigned ArgNo, uint64_t Index,
                           APValue &Result) = 0;
  /// Reads \p Count elements of pointer argument \p ArgNo.
  bool readArray(unsigned ArgNo, uint64_t Count,
                 SmallVectorImpl<APValue> &Result);
  /// Reads \p Count code units of character-pointer argument \p ArgNo into
  /// \p Result (one byte per code unit: char and char8_t strings).
  bool readString(unsigned ArgNo, uint64_t Count, std::string &Result);

  /// Result helpers: an integer or bool of the call's result type.
  APValue makeInt(uint64_t V) const;
  APValue makeInt(const llvm::APSInt &V) const;
  APValue makeBool(bool V) const { return makeInt(V ? 1 : 0); }
  /// A pointer to the first character of a static NUL-terminated string
  /// object holding \p Str, of element type \p CharTy (char or char8_t).
  APValue makeStaticString(StringRef Str, QualType CharTy) const;
};

/// Whether \p BuiltinID is a metafunction builtin handled by this core.
bool isMetaBuiltin(const ASTContext &C, unsigned BuiltinID);

/// Evaluates the metafunction builtin \p BuiltinID on \p Args.
bool evaluate(unsigned BuiltinID, MetaContext &Ctx, ArrayRef<MetaArg> Args,
              APValue &Result);

/// The entry point of each group: sets \p Handled if \p BuiltinID belongs to
/// the group, and then returns whether the evaluation succeeded.
#define META_GROUP(Name)                                                       \
  bool evaluateMeta##Name(unsigned BuiltinID, MetaContext &Ctx,                \
                          ArrayRef<MetaArg> Args, APValue &Result,             \
                          bool &Handled);
#include "clang/AST/MetaGroups.def"

//===----------------------------------------------------------------------===//
// Shared helpers (MetaCommon.cpp). Groups append their sections below.
//===----------------------------------------------------------------------===//

} // namespace meta
} // namespace clang

#endif // LLVM_CLANG_LIB_AST_META_METAEVAL_H
