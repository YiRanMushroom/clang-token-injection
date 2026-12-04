//===--- ParseAddedMembers.cpp - Member-declarations added to a class -----===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// TokenInjectionParser::MemberDeclarationScope: which member-declarations of
// a class metaprogramming added, and their tokens as written, for the symbol
// names of added members (T4-HASH, SemaAddedMembers.cpp).
//
//===----------------------------------------------------------------------===//

#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclGroup.h"
#include "clang/Parse/TokenInjectionParser.h"
#include "clang/Sema/SemaTokenInjection.h"

using namespace clang;

TokenInjectionParser::MemberDeclarationScope::MemberDeclarationScope(
    TokenInjectionParser &TIP, Decl *TagDecl)
    : TIP(TIP) {
  auto *RD = dyn_cast_or_null<CXXRecordDecl>(TagDecl);
  if (!RD || !TIP.P.getLangOpts().TokenInjection || !TIP.LogInjected)
    return;
  // Added: the first token comes from an injected token sequence (one entry
  // of the log: a queued or added sequence, a macro expansion) other than
  // the one the class is defined in, if any (GCC: the injected buffer, by
  // location discriminator). The members of a class written wholly in
  // injected tokens are written members.
  First = TIP.P.Tok.getLocation();
  std::optional<unsigned> Entry = TIP.getInjectedEntry(First);
  if (!Entry || Entry == TIP.getInjectedEntry(RD->getLocation()))
    return;
  Class = RD;
}

void TokenInjectionParser::MemberDeclarationScope::finish(DeclGroupRef G) {
  if (!Class || G.isNull())
    return;
  // From the first token to the last one consumed (the current token is the
  // one after the member-declaration).
  SmallVector<Token, 32> Toks;
  if (!TIP.getWrittenTokens(First, TIP.P.PrevTokLocation, Toks))
    return;
  // As the parser reads them: GCC hashes the splice an entity token is.
  SmallVector<Token, 32> Shaped;
  TIP.shapeEntityTokens(Toks, Shaped);
  SmallVector<Decl *, 4> Decls(G.begin(), G.end());
  TIP.P.Actions.TokenInjection().onAddedMemberDeclaration(Class, Decls,
                                                          Shaped);
}
