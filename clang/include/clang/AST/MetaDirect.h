//===--- MetaDirect.h - Metafunctions called without an evaluator -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  The metafunction builtins called directly by the compiler, with no
//  expression evaluated: the native queries (recon/spec/behavior.md 4.4,
//  "the compiler answers a query directly, with the same compiler code that
//  implements the std::meta function"). The core is the evaluators' own
//  (clang/lib/AST/Meta, meta::evaluate); this is a third adapter.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_METADIRECT_H
#define LLVM_CLANG_AST_METADIRECT_H

#include "clang/AST/APValue.h"
#include "clang/AST/Reflection.h"
#include "clang/Basic/PartialDiagnostic.h"
#include "clang/Basic/SourceLocation.h"
#include "llvm/ADT/ArrayRef.h"
#include <optional>
#include <string>
#include <vector>

namespace clang {

class ASTContext;
class DeclContext;
class Expr;
class SemaProxy;
class TemplateArgument;

namespace meta {

/// One argument of a direct call.
struct DirectArg {
  /// An expression of the parameter's type (for its type and value
  /// category): a placeholder, never evaluated.
  const Expr *E = nullptr;
  /// The value. A pointer argument is a null pointer, or anything when
  /// Array is given.
  APValue Value;
  /// For a pointer argument: the elements it points to, read and written by
  /// the metafunction.
  std::vector<APValue> *Array = nullptr;
};

/// Calls the metafunction builtin \p BuiltinID on \p Args, at \p Loc, with
/// \p ResultType as the type of its result, through \p SP (Sema's services
/// and effects). On failure, sets \p Error to the message the evaluation
/// would give (the std::meta::exception, or the note) and returns false.
bool evaluateDirect(ASTContext &C, SemaProxy &SP, unsigned BuiltinID,
                    QualType ResultType, SourceLocation Loc,
                    llvm::ArrayRef<DirectArg> Args, APValue &Result,
                    std::string &Error);

/// The text of a string a metafunction returned (makeStaticString), or
/// nullopt if \p V is not one.
std::optional<std::string> staticStringOf(const APValue &V);

/// The kind number of the type trait (__builtin_meta_type_trait) or type
/// transformation (__builtin_meta_type_transform) of std::meta named
/// \p Name ("is_void_type", "remove_const"), or nullopt.
std::optional<unsigned> typeTraitKind(llvm::StringRef Name);
std::optional<unsigned> typeTransformKind(llvm::StringRef Name);

/// The place source_location_of(r) gives: the location of what \p R
/// reflects and the context it is in (invalid and null if it has none).
void sourceLocationOf(ReflectionValue R, SourceLocation &Loc,
                      const DeclContext *&DC);

/// The reflection template_arguments_of gives for the template argument
/// \p Arg, which is not an expression or a pack (the converted argument of
/// a specialization); false for one that is.
bool reflectTemplateArgument(const ASTContext &C, const TemplateArgument &Arg,
                             ReflectionValue &Result);

/// The text symbol_of gives for the std::meta::operators value \p Value, or
/// nullopt if it is not an enumerator.
std::optional<llvm::StringRef> operatorSymbol(uint64_t Value);

} // namespace meta
} // namespace clang

#endif
