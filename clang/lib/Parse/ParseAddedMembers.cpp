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
// names of added members (SemaAddedMembers.cpp) and the final class
// definitions (-fdump-lang-class-final, TokenInjectionDump).
//
//===----------------------------------------------------------------------===//

#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclGroup.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/TokenInjectionDump.h"
#include "clang/Parse/TokenInjectionParser.h"
#include "clang/Sema/SemaTokenInjection.h"

using namespace clang;

TokenInjectionParser::MemberDeclarationScope::MemberDeclarationScope(
    TokenInjectionParser &TIP, Decl *TagDecl)
    : TIP(TIP), Outer(TIP.InnermostMemberDeclaration) {
  // A class template's members are those of its pattern.
  if (auto *CTD = dyn_cast_or_null<ClassTemplateDecl>(TagDecl))
    TagDecl = CTD->getTemplatedDecl();
  auto *RD = dyn_cast_or_null<CXXRecordDecl>(TagDecl);
  if (!RD || !TIP.P.getLangOpts().TokenInjection || !TIP.LogInjected)
    return;
  // Added: the first token comes from an injected token sequence (one entry
  // of the log: a queued or added sequence, a macro expansion) other than
  // the one the class is defined in, if any. The members of a class written wholly in
  // injected tokens are written members.
  First = DumpFirst = TIP.P.Tok.getLocation();
  std::optional<unsigned> E = TIP.getInjectedEntry(First);
  Added = E && E != TIP.getInjectedEntry(RD->getLocation()) &&
          !TIP.InjectedLog[*E].Written;
  if (!Added && !TIP.P.Actions.TokenInjection().getClassFinalDump())
    return;
  if (Added)
    Entry = *E;
  Class = RD;
  TIP.InnermostMemberDeclaration = this;
}

TokenInjectionParser::MemberDeclarationScope::~MemberDeclarationScope() {
  if (Class)
    TIP.InnermostMemberDeclaration = Outer;
}

void TokenInjectionParser::MemberDeclarationScope::finish(DeclGroupRef G) {
  if (!Class || G.isNull())
    return;
  // From the first token to the last one consumed (the current token is the
  // one after the member-declaration).
  SmallVector<Token, 32> Toks;
  if (!TIP.getWrittenTokens(First, TIP.P.PrevTokLocation, Toks))
    return;
  // As the parser reads them: an entity token as the splice it is, the form
  // added members are hashed in.
  SmallVector<Token, 32> Shaped;
  TIP.shapeEntityTokens(Toks, Shaped);
  SmallVector<Decl *, 4> Decls(G.begin(), G.end());
  SemaTokenInjection &STI = TIP.P.Actions.TokenInjection();
  std::string Tag;
  if (Added)
    Tag = STI.onAddedMemberDeclaration(Class, Decls, Shaped);
  TokenInjectionDump *Dump = STI.getClassFinalDump();
  if (!Dump)
    return;
  // The dump shows the member-declaration without its decorators.
  ArrayRef<Token> Written = Shaped;
  if (DumpFirst != First)
    while (!Written.empty() && Written.front().getLocation() != DumpFirst)
      Written = Written.drop_front();
  TokenInjectionDump::Origin By;
  if (Added) {
    // The tokens of several injections may be parsed as one run (a block's
    // in place): the member's own expansion says who queued it.
    FileID FID = TIP.P.PP.getSourceManager().getFileID(First);
    if (First.isMacroID() && Dump->hasExpansionCall(FID)) {
      By = Dump->originOf(First, FID, /*MacroCall=*/false);
    } else {
      const InjectedTokens &E = TIP.InjectedLog[Entry];
      By.Who = E.DumpWho.empty() ? "<injection>" : E.DumpWho;
      By.Where = E.DumpWhere.isValid() ? E.DumpWhere : First;
      By.Kind = TokenInjectionDump::Origin::Kinds(E.DumpKind);
      By.Decorator = E.DumpDecorator;
    }
  }
  Dump->noteMember(Class, Decls, Written, Added ? &By : nullptr, Tag);
}
