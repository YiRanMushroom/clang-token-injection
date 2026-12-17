//===--- DeclOfTokens.h - std::meta::decl_of's tokens -----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The tokens std::meta::decl_of gives (recon/spec/behavior.md 12.2), for the
// metafunction and for the declaration a token decorator brought in by
// then() receives on a specialization.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_DECLOFTOKENS_H
#define LLVM_CLANG_AST_DECLOFTOKENS_H

#include "clang/Basic/LLVM.h"
#include "llvm/ADT/STLFunctionalExtras.h"
#include "llvm/ADT/SmallVector.h"

namespace clang {
class APValue;
class ASTContext;
class ParmVarDecl;
class Token;
class TokenSequence;

enum class DeclOfResult { Ok, NotDeclaration, NotLexed };

/// The start of a declaration of the kind of the entity \p R reflects, up to
/// and including its name, appended to \p Out (locations invalid). \p Lex
/// spells a name that is not an identifier (an operator function's).
/// \p Unparsed gives the tokens of a written default argument not parsed
/// yet (after '='), or null.
DeclOfResult declOfTokens(
    ASTContext &C, const APValue &R, SmallVectorImpl<Token> &Out,
    llvm::function_ref<bool(StringRef, SmallVectorImpl<Token> &)> Lex,
    llvm::function_ref<const TokenSequence *(const ParmVarDecl *)> Unparsed =
        nullptr);

} // namespace clang

#endif // LLVM_CLANG_AST_DECLOFTOKENS_H
