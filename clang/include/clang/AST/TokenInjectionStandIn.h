//===--- TokenInjectionStandIn.h - Parsed code for rewritten code -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// For tools that walk the code as written (clangd, libIndex): the parsed code
// that stands for code the parser rewrote or kept as tokens. Every tool gets
// the same stand-in, so that a declaration found by one is the one the others
// refer to.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_TOKENINJECTIONSTANDIN_H
#define LLVM_CLANG_AST_TOKENINJECTIONSTANDIN_H

namespace clang {

class CXXRecordDecl;
class Decl;
class NamedDecl;
class Stmt;

/// Spec 2.4a (-fexperimental-macro-support): \p Body, the body of a template
/// (a function template, or a member function of a class template) kept as
/// tokens because it uses macros, is parsed only for each specialization. The
/// body of the first specialization that has one stands for it: its tokens
/// are the template's, at their locations. Null if \p Body is not kept or no
/// specialization has a body.
Stmt *getKeptBodyStandIn(const Stmt *Body);

/// Spec 3a.2: the specialization whose members stand for the member list of
/// the class template pattern \p RD, kept as tokens (the pattern has no
/// members of its own, other than constructors read for deduction): the first
/// complete one that is not an explicit specialization. Null if \p RD's member
/// list is not kept or no such specialization exists.
CXXRecordDecl *getKeptMembersStandIn(const CXXRecordDecl *RD);

/// Spec 3a.2: \p D, a member of a specialization of a class template whose
/// member list is kept as tokens, read from those tokens: the member of the
/// stand-in (getKeptMembersStandIn) spelled by the same tokens, which stands
/// for the template's member, as the pattern's member does for a member
/// instantiated from it (it may be \p D itself). Null if \p D is not such a
/// member.
const NamedDecl *getKeptMemberStandIn(const NamedDecl *D);

/// Spec 16d: the code written in a `static { }` block, if \p D is the
/// implicit declaration made for it (`__static_block.N`: a static member
/// function whose body is the block, or a variable whose initializer calls a
/// lambda whose body is the block); null otherwise.
Stmt *getStaticBlockCode(const Decl *D);

} // namespace clang

#endif
