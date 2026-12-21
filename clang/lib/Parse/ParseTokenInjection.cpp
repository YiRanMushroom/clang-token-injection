//===--- ParseTokenInjection.cpp - Parser part of token injection ---------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the parser part of the token injection extension: the
// hook entry points of TokenInjectionParser and the parsing of injected tokens
// on behalf of Sema (sema::TokenInjectionHandler).
//
//===----------------------------------------------------------------------===//

#include "clang/AST/ASTConsumer.h"
#include "clang/AST/ConstevalProfiler.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/StmtTokenInjection.h"
#include "clang/AST/TokenInjectionDump.h"
#include "clang/AST/TokenSequence.h"
#include "clang/Basic/DiagnosticParse.h"
#include "clang/Basic/DiagnosticSema.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Parse/RAIIObjectsForParser.h"
#include "clang/Parse/TokenInjectionParser.h"
#include "clang/Sema/CodeCompleteConsumer.h"
#include "clang/Sema/EffectJournal.h"
#include "clang/Sema/EnterExpressionEvaluationContext.h"
#include "clang/Sema/Lookup.h"
#include "clang/AST/ASTLambda.h"
#include "clang/Sema/Scope.h"
#include "clang/Sema/ScopeInfo.h"
#include "clang/Sema/SemaCodeCompletion.h"
#include "clang/Sema/SemaOpenEntity.h"
#include "clang/Sema/SemaReflection.h"
#include "clang/Sema/SemaTokenInjection.h"
#include "clang/AST/Mangle.h"
#include "llvm/ADT/ScopeExit.h"
#include "llvm/Support/xxhash.h"
#include "llvm/Support/TimeProfiler.h"
#include <optional>

using namespace clang;

static bool isOpenBracket(const Token &T) {
  return T.isOneOf(tok::l_paren, tok::l_square, tok::l_brace);
}

static bool isCloseBracket(const Token &T) {
  return T.isOneOf(tok::r_paren, tok::r_square, tok::r_brace);
}

/// A punctuator token of kind \p K at \p Loc.
static Token punctuatorAt(tok::TokenKind K, SourceLocation Loc) {
  Token T;
  T.startToken();
  T.setKind(K);
  T.setLocation(Loc);
  const char *Spelling = tok::getPunctuatorSpelling(K);
  T.setLength(Spelling ? strlen(Spelling) : 0);
  return T;
}

TokenInjectionParser::TokenInjectionParser(Parser &P) : P(P) {
  P.getActions().TokenInjection().setTokenInjectionHandler(this);
  P.getPreprocessor().setTIPlainMacroHandler(this);
}

TokenInjectionParser::~TokenInjectionParser() {
  P.getActions().TokenInjection().setTokenInjectionHandler(nullptr);
  P.getPreprocessor().setTIPlainMacroHandler(nullptr);
}

//===----------------------------------------------------------------------===//
// Hook entry points
//===----------------------------------------------------------------------===//

bool TokenInjectionParser::onStatementStart(Parser::ParsedStmtContext StmtCtx,
                                            StmtResult &Result) {
  return false;
}

bool TokenInjectionParser::onDeclarationStart(Parser::DeclGroupPtrTy &Result) {
  return false;
}

bool TokenInjectionParser::onMemberDeclarationStart(
    AccessSpecifier AS, Parser::DeclGroupPtrTy &Result) {
  return false;
}

bool TokenInjectionParser::onPrimaryExpression(ExprResult &Result) {
  return false;
}

bool TokenInjectionParser::onPostfixSuffix(ExprResult &LHS) { return false; }

void TokenInjectionParser::onStatementEnd(Parser::StmtVector &Stmts,
                                          Parser::ParsedStmtContext StmtCtx,
                                          ArrayRef<LabelDecl *> PrecedingLabels,
                                          StmtResult &Res) {
  if (Decl *Sub = std::exchange(SubstatementBlock, nullptr)) {
    auto *DS = dyn_cast_or_null<DeclStmt>(Res.get());
    if (DS && DS->isSingleDecl() && DS->getSingleDecl() == Sub) {
      StmtResult Body = P.ParseCompoundStatement();
      Stmt *Both[] = {DS, Body.get()};
      Res = Body.isInvalid()
                ? StmtError()
                : CompoundStmt::Create(P.Actions.Context, Both,
                                       FPOptionsOverride(), DS->getBeginLoc(),
                                       Body.get()->getEndLoc());
      return;
    }
  }
  Decl *Block = PlaceholderBlock;
  if (!Block)
    return;
  auto *DS = dyn_cast_or_null<DeclStmt>(Res.get());
  if (!DS || !DS->isSingleDecl() || DS->getSingleDecl() != Block)
    return;
  // In a function template: the block is evaluated, and what it injects
  // parsed, once per instantiation; its statement becomes the
  // placeholder, which records the names visible here.
  SmallVector<Stmt *, 8> Placed;
  PlaceholderBlock = nullptr;
  Placed.push_back(P.Actions.TokenInjection().BuildInjectedTokensStmt(
      PlaceholderSite, DS, /*Tokens=*/nullptr, DS->getSourceRange(),
      InjectedTokensForm::Statements));
  // Directly in a compound statement, the context is Compound: a label,
  // case or default label and a substatement position all clear
  // AllowStandaloneOpenMPDirectives (and the statement after a label is
  // parsed through ParseStatement, whose statement vector is not the
  // compound statement's).
  if ((StmtCtx & Parser::ParsedStmtContext::Compound) ==
          Parser::ParsedStmtContext::Compound &&
      PrecedingLabels.empty()) {
    // In a compound statement: the statements follow the block in it (a
    // block of their own would end the lifetime of their variables).
    Stmts.append(Placed.begin(), Placed.end());
    Res = StmtEmpty();
    return;
  }
  // A substatement, or the statement of a label, case or default label: the
  // block and the statements are its compound statement. Their names were
  // declared in its scope.
  Res = CompoundStmt::Create(P.Actions.Context, Placed, FPOptionsOverride(),
                             DS->getBeginLoc(), DS->getEndLoc());
}

/// Tokens of the kinds and spellings \p Spelled, spelled in the scratch
/// buffer.
static SmallVector<Token, 16>
scratchTokens(Preprocessor &PP,
              ArrayRef<std::pair<tok::TokenKind, StringRef>> Spelled) {
  SmallVector<Token, 16> Toks;
  SmallVector<StringRef, 16> Spellings;
  for (auto [K, Spelling] : Spelled) {
    Token T;
    T.startToken();
    T.setKind(K);
    if (K == tok::identifier || tok::getKeywordSpelling(K))
      T.setIdentifierInfo(&PP.getIdentifierTable().get(Spelling));
    Toks.push_back(T);
    Spellings.push_back(Spelling);
  }
  PP.spellTokensInScratch(Toks, Spellings);
  return Toks;
}

void TokenInjectionParser::onAfterConstevalBlock(Decl *D) {
  // What the block queued with queue_injection is put into the source at the
  // position of the block, in the order of the calls, and the parser goes on
  // from it as if it had been written there (it continues with the tokens
  // after the block). Tokens queued for a namespace are parsed there now.
  auto *Block = dyn_cast_or_null<ConstevalBlockDecl>(D);
  bool Paren = std::exchange(InParenBlock, false);
  if (!Block)
    return;
  DeclContext *DC = Block->getDeclContext();
  // Template code parsed at an instantiation is in the context of the
  // pattern, but its names are bound: the block has run.
  if (DC->isDependentContext() &&
      !(Paren && P.Actions.TokenInjection().isParsingTemplateCode())) {
    waitForInstantiation(Block, Paren);
    return;
  }
  // A block in injected tokens that injects a block, nested more than
  // -fexpansion-depth deep, is an error.
  unsigned Depth = nestingDepth(Block->getLocation());
  if (unsigned Max = P.getLangOpts().ExpansionDepth; Max && Depth >= Max) {
    P.Actions.TokenInjection().getEffectJournal().takePendingInjections(Block);
    P.Diag(Block->getLocation(), diag::err_ti_expansion_depth) << Max;
    return;
  }
  SmallVector<Token, 32> InPlace = takeQueuedInjections(Block, Depth, Paren);
  // The tokens queue_resume_at removes from the block's input.
  unsigned Skip = Paren ? 0 : takeInputSkip(Block);
  if (InPlace.empty() && !Paren && !Skip)
    return;
  prepareInjectedTokens(InPlace, /*Runs=*/{});
  if (Paren) {
    // (consteval { }): the caller replaces the construct.
    ParenBlockTokens = std::move(InPlace);
    return;
  }
  // A substatement (not directly in a compound statement): the block and
  // the statements are its compound statement, as for a block of a template
  // (onStatementEnd parses them in braces).
  if (DC->isFunctionOrMethod() && !InPlace.empty() &&
      !P.getCurScope()->isCompoundStmtScope()) {
    SubstatementBlock = Block;
    SmallVector<Token, 16> Braces =
        scratchTokens(P.PP, {{tok::l_brace, "{"}, {tok::r_brace, "}"}});
    InPlace.insert(InPlace.begin(), Braces[0]);
    InPlace.push_back(Braces[1]);
  }
  // In front of the current token, the first token after the block (or the
  // first after those removed).
  Preprocessor::CurrentTokenMark Begin = P.PP.markCurrentToken(P.Tok);
  for (unsigned I = 0; I != Skip; ++I)
    P.ConsumeAnyToken();
  InPlace.push_back(P.Tok);
  spliceTokens(Begin, InPlace);
}

void TokenInjectionParser::waitForInstantiation(ConstevalBlockDecl *Block,
                                                bool Paren) {
  // In a template, the block is evaluated once per instantiation, also if it
  // depends on no template parameter, and what it injects is parsed there. A
  // member of a class template is found by the instantiation of the class;
  // in a function, onStatementEnd makes the block's statement a placeholder
  // with the names visible here.
  DeclContext *DC = Block->getDeclContext();
  if (!DC->isFunctionOrMethod() || Paren)
    return;
  PlaceholderBlock = Block;
  // At the instantiation, names are looked up from here.
  PlaceholderSite = P.Actions.TokenInjection().captureWaitingSite(
      P.getCurScope(), DC, P.TemplateParameterDepth, Block->getLocation());
}

SmallVector<Token, 32>
TokenInjectionParser::takeQueuedInjections(ConstevalBlockDecl *Block,
                                           unsigned Depth, bool Paren) {
  SmallVector<Token, 32> InPlace;
  for (const sema::PendingInjection &E :
       P.Actions.TokenInjection().getEffectJournal().takePendingInjections(
           Block)) {
    // Both forms take effect in the order of the calls. Tokens queued for
    // the block before an injection into a namespace are parsed first, where
    // the block stands.
    if (E.Target && !InPlace.empty() && !Paren) {
      parseInPlaceNow(Block, InPlace);
      InPlace.clear();
    }
    SmallVector<Token, 32> Toks;
    if (beginInjection(E.Target, E.Seq, E.Site, Toks,
                       SrcMgr::ExpansionKind::Injection, Depth + 1,
                       E.Call.getBegin()))
      InPlace.append(Toks.begin(), Toks.end());
  }
  return InPlace;
}

void TokenInjectionParser::parseInPlaceNow(ConstevalBlockDecl *Block,
                                           ArrayRef<Token> Toks) {
  Sema &S = P.Actions;
  DeclContext *DC = Block->getDeclContext();
  InjectionContext Ctx;
  Ctx.Loc = Block->getLocation();
  Ctx.Context = DC;
  Ctx.Owner = cast<Decl>(DC);
  if (auto *RD = dyn_cast<CXXRecordDecl>(DC)) {
    // Members of the class being defined, at the access of the block.
    sema::OpenClass *OC = S.OpenEntity().getOpenClass(RD);
    InjectionSite At;
    At.Context = RD;
    At.Loc = Ctx.Loc;
    AccessSpecifier AS = Block->getAccess();
    if (AS == AS_none)
      AS = RD->isClass() ? AS_private : AS_public;
    S.OpenEntity().addMembers(*OC, Toks, At, AS);
    return;
  }
  InjectedResult Result;
  if (DC->isFunctionOrMethod()) {
    // Statements of the block statement, after it (onBlockStatementEnd).
    Ctx.InPlace = true;
    Ctx.TemplateDepth = P.TemplateParameterDepth;
    ParseInjected(InjectedPosition::StatementSeq, Toks, Ctx, Result);
    BlockStatements.append(Result.Stmts.begin(), Result.Stmts.end());
    return;
  }
  ParseInjected(InjectedPosition::DeclarationSeq, Toks, Ctx, Result);
}

/// Where the note of the run-time code \p E points: at what queued it in the
/// user's code, the decorated declaration or the consteval block (also the
/// one of a macro call), not at the call of at_runtime in the metafunction.
static SourceRange atRuntimeSite(const sema::PendingInjection &E) {
  if (E.Source.Decorated && E.Source.Decorated->getLocation().isValid())
    return E.Source.Decorated->getLocation();
  if (E.Source.Block && E.Source.Block->getLocation().isValid())
    return E.Source.Block->getLocation();
  return E.Site;
}

/// The template specialization (not an explicit one) \p E was queued in: the
/// decorated one, or one that encloses the block or the decorated
/// declaration; null if none.
static const Decl *atRuntimeSpecialization(const sema::PendingInjection &E) {
  const Decl *D = E.Source.Decorated;
  if (!D && E.Source.Block)
    D = Decl::castFromDeclContext(E.Source.Block->getDeclContext());
  for (; D && !isa<TranslationUnitDecl, NamespaceDecl>(D);
       D = Decl::castFromDeclContext(D->getDeclContext())) {
    if (const auto *CTS = dyn_cast<ClassTemplateSpecializationDecl>(D);
        CTS && CTS->getSpecializationKind() != TSK_ExplicitSpecialization)
      return CTS;
    if (const auto *VTS = dyn_cast<VarTemplateSpecializationDecl>(D);
        VTS && VTS->getSpecializationKind() != TSK_ExplicitSpecialization)
      return VTS;
    if (const auto *FD = dyn_cast<FunctionDecl>(D);
        FD && FD->isTemplateInstantiation())
      return FD;
  }
  return nullptr;
}

bool TokenInjectionParser::emitAtRuntime() {
  sema::EffectJournal &J = P.Actions.TokenInjection().getEffectJournal();
  bool Any = false;
  for (SmallVector<sema::PendingInjection, 2> Taken = J.takeAtRuntime();
       !Taken.empty(); Taken = J.takeAtRuntime())
    for (const sema::PendingInjection &E : Taken) {
      emitAtRuntime(E.Target, E.Seq, atRuntimeSite(E),
                    atRuntimeSpecialization(E));
      Any = true;
    }
  return Any;
}

/// The mangled name of \p Specialization (a complete object's for a
/// constructor or destructor).
static std::string mangledSpecialization(ASTContext &C,
                                         const Decl *Specialization) {
  std::unique_ptr<MangleContext> MC(C.createMangleContext());
  std::string Key;
  llvm::raw_string_ostream OS(Key);
  if (const auto *RD = dyn_cast<CXXRecordDecl>(Specialization))
    MC->mangleCanonicalTypeName(C.getCanonicalTagType(RD), OS);
  else if (const auto *CD = dyn_cast<CXXConstructorDecl>(Specialization))
    MC->mangleName(GlobalDecl(CD, Ctor_Complete), OS);
  else if (const auto *DD = dyn_cast<CXXDestructorDecl>(Specialization))
    MC->mangleName(GlobalDecl(DD, Dtor_Complete), OS);
  else
    MC->mangleName(GlobalDecl(cast<NamedDecl>(Specialization)), OS);
  return Key;
}

std::string
TokenInjectionParser::atRuntimeEntryName(const TokenSequence *Stmts,
                                         const Decl *Specialization) {
  unsigned Index = AtRuntimeCount++;
  if (!Specialization)
    return ("__at_runtime." + Twine(Index)).str();
  // An entry of a template specialization runs once in the program, as a
  // static block of a class template does: an inline variable whose name
  // every translation unit that forms the specialization gives it, from the
  // specialization, the tokens and their occurrence there.
  ASTContext &C = P.Actions.Context;
  std::string Text;
  for (const Token &T : Stmts->tokens()) {
    Text += TokenSequence::printToken(T, C);
    Text += ' ';
  }
  std::string Key = mangledSpecialization(C, Specialization) + '.' +
                    llvm::utohexstr(llvm::xxh3_64bits(Text));
  unsigned N = AtRuntimeSpecializationEntries[Key]++;
  return ("__at_runtime." + Key + "." + Twine(N)).str();
}

void TokenInjectionParser::emitAtRuntime(Decl *Namespace,
                                         const TokenSequence *Stmts,
                                         SourceRange Site,
                                         const Decl *Specialization) {
  // At the end of the translation unit, in the namespace of the code that
  // queued them:
  //   [[maybe_unused]] static const bool __at_runtime.N
  //     = ([] { STMTS } (), true);
  // The name cannot be written; the variable is implicit
  // (onInitializerStart), so members_of leaves it out.
  IdentifierInfo *Var =
      &P.PP.getIdentifierTable().get(atRuntimeEntryName(Stmts, Specialization));
  SmallVector<Token, 64> Toks = scratchTokens(
      P.PP, {{tok::l_square, "["},
             {tok::l_square, "["},
             {tok::identifier, "maybe_unused"},
             {tok::r_square, "]"},
             {tok::r_square, "]"},
             Specialization ? std::pair{tok::kw_inline, StringRef("inline")}
                            : std::pair{tok::kw_static, StringRef("static")},
             {tok::kw_const, "const"},
             {tok::kw_bool, "bool"},
             {tok::identifier, Var->getName()},
             {tok::equal, "="},
             {tok::l_paren, "("},
             {tok::l_square, "["},
             {tok::r_square, "]"},
             {tok::l_brace, "{"}});
  Toks.append(Stmts->tokens().begin(), Stmts->tokens().end());
  Toks.append(scratchTokens(P.PP, {{tok::r_brace, "}"},
                                   {tok::l_paren, "("},
                                   {tok::r_paren, ")"},
                                   {tok::comma, ","},
                                   {tok::kw_true, "true"},
                                   {tok::r_paren, ")"},
                                   {tok::semi, ";"}}));
  SmallVector<Token, 64> Relocated;
  AtRuntimeVariable = Var;
  beginInjection(Namespace, TokenSequence::create(P.Actions.Context, Toks),
                 Site, Relocated, SrcMgr::ExpansionKind::AtRuntime);
  AtRuntimeVariable = nullptr;
}

void TokenInjectionParser::enterTokensBeforeCurrent(
    SmallVectorImpl<Token> &Toks) {
  Toks.push_back(P.Tok);
  auto Buf = std::make_unique<Token[]>(Toks.size());
  llvm::copy(Toks, Buf.get());
  P.PP.EnterTokenStream(std::move(Buf), Toks.size(),
                        /*DisableMacroExpansion=*/true, /*IsReinject=*/true);
  P.ConsumeAnyToken(/*ConsumeCodeCompletionTok=*/true);
}

std::optional<unsigned>
TokenInjectionParser::staticBlockForbiddenScope() const {
  for (const DeclContext *DC = P.Actions.CurContext; DC; DC = DC->getParent()) {
    if (DC->isFunctionOrMethod())
      return 0;
    if (const auto *RD = dyn_cast<CXXRecordDecl>(DC); RD && !RD->getDeclName())
      return 1;
  }
  return std::nullopt;
}

IdentifierInfo *TokenInjectionParser::nextStaticBlockName(std::string &Name) {
  const DeclContext *DC =
      P.Actions.CurContext->getRedeclContext()->getPrimaryContext();
  // A namespace may have blocks from an AST file already.
  IdentifierInfo *Var;
  do {
    Name = ("__static_block." + Twine(StaticBlockCounts[DC]++)).str();
    Var = &P.PP.getIdentifierTable().get(Name);
  } while (DC->isFileContext() && !DC->lookup(Var).empty());
  return Var;
}

/// A token of kind \p K at \p Loc with no spelling of its own: \p II, or the
/// keyword's identifier.
static Token unspelledToken(Preprocessor &PP, tok::TokenKind K,
                            SourceLocation Loc, IdentifierInfo *II = nullptr) {
  Token T;
  T.startToken();
  T.setKind(K);
  T.setLocation(Loc);
  if (!II && (K == tok::identifier || tok::getKeywordSpelling(K)))
    II = &PP.getIdentifierTable().get(tok::getKeywordSpelling(K));
  if (II)
    T.setIdentifierInfo(II);
  return T;
}

/// Appends the tokens of a static block \p Block of a class, named \p Name
/// (identifier \p Var), at 'static' \p StaticLoc and '}' \p End: in a
/// complete-class context, the body of a static member function, which the
/// variable calls.
///   static void __static_block.N() { BLOCK }
///   inline static bool __static_block.N.run = (__static_block.N(), true);
static void appendMemberStaticBlock(Preprocessor &PP,
                                    SmallVectorImpl<Token> &Toks,
                                    const CachedTokens &Block,
                                    IdentifierInfo *Var, StringRef Name,
                                    SourceLocation StaticLoc,
                                    SourceLocation End) {
  for (tok::TokenKind K : {tok::kw_static, tok::kw_void})
    Toks.push_back(unspelledToken(PP, K, StaticLoc));
  Toks.push_back(unspelledToken(PP, tok::identifier, StaticLoc, Var));
  for (tok::TokenKind K : {tok::l_paren, tok::r_paren})
    Toks.push_back(unspelledToken(PP, K, StaticLoc));
  Toks.append(Block.begin(), Block.end());
  for (tok::TokenKind K : {tok::kw_inline, tok::kw_static, tok::kw_bool})
    Toks.push_back(unspelledToken(PP, K, End));
  Toks.push_back(
      unspelledToken(PP, tok::identifier, End,
                     &PP.getIdentifierTable().get(Name.str() + ".run")));
  for (tok::TokenKind K : {tok::equal, tok::l_paren})
    Toks.push_back(unspelledToken(PP, K, End));
  Toks.push_back(unspelledToken(PP, tok::identifier, End, Var));
  for (tok::TokenKind K : {tok::l_paren, tok::r_paren})
    Toks.push_back(unspelledToken(PP, K, End));
}

/// Appends the tokens of a static block \p Block of a namespace or a block
/// scope (\p InBlock: it captures by reference), as the initializer of a
/// variable \p Var at 'static' \p StaticLoc and '}' \p End:
///   static bool __static_block.N = ([] { BLOCK } ()
static void appendVariableStaticBlock(Preprocessor &PP,
                                      SmallVectorImpl<Token> &Toks,
                                      const CachedTokens &Block,
                                      IdentifierInfo *Var, bool InBlock,
                                      SourceLocation StaticLoc,
                                      SourceLocation End) {
  for (tok::TokenKind K : {tok::kw_static, tok::kw_bool})
    Toks.push_back(unspelledToken(PP, K, StaticLoc));
  Toks.push_back(unspelledToken(PP, tok::identifier, StaticLoc, Var));
  for (tok::TokenKind K : {tok::equal, tok::l_paren, tok::l_square})
    Toks.push_back(unspelledToken(PP, K, StaticLoc));
  if (InBlock)
    Toks.push_back(unspelledToken(PP, tok::amp, StaticLoc));
  Toks.push_back(unspelledToken(PP, tok::r_square, StaticLoc));
  Toks.append(Block.begin(), Block.end());
  for (tok::TokenKind K : {tok::l_paren, tok::r_paren})
    Toks.push_back(unspelledToken(PP, K, End));
}

TokenInjectionParser::StaticBlock
TokenInjectionParser::enterStaticBlock(StaticBlockSite Site) {
  if (P.NextToken().isNot(tok::l_brace))
    return StaticBlock::None;
  SourceLocation StaticLoc = P.ConsumeToken();
  // Not in a local class or an unnamed class, nor in a class nested in one,
  // where standard C++ has no static data member.
  if (Site == StaticBlockSite::Member)
    if (std::optional<unsigned> Kind = staticBlockForbiddenScope()) {
      P.Diag(StaticLoc, diag::err_ti_static_block_local_class) << *Kind;
      P.ConsumeBrace();
      P.SkipUntil(tok::r_brace);
      return StaticBlock::Dropped;
    }
  P.Actions.TokenInjection().noteStaticBlock(StaticLoc);
  CachedTokens Block;
  Block.push_back(P.Tok);
  P.ConsumeBrace();
  if (!P.ConsumeAndStoreUntil(tok::r_brace, Block, /*StopAtSemi=*/false)) {
    P.Diag(P.Tok, diag::err_expected) << tok::r_brace;
    return StaticBlock::Dropped;
  }
  std::string Name;
  IdentifierInfo *Var = nextStaticBlockName(Name);
  // The tokens around the block have no spelling of their own: they stand at
  // the 'static' and at the '}'.
  SourceLocation End = Block.back().getLocation();
  SmallVector<Token, 80> Toks;
  if (Site == StaticBlockSite::Member) {
    StaticBlockFunction = Var;
    appendMemberStaticBlock(P.PP, Toks, Block, Var, Name, StaticLoc, End);
  } else {
    appendVariableStaticBlock(P.PP, Toks, Block, Var,
                              Site == StaticBlockSite::Block, StaticLoc, End);
  }
  for (tok::TokenKind K : {tok::comma, tok::kw_true, tok::r_paren, tok::semi})
    Toks.push_back(unspelledToken(P.PP, K, End));
  enterTokensBeforeCurrent(Toks);
  return StaticBlock::Entered;
}

void TokenInjectionParser::finishStaticBlock(Decl *D) {
  auto *VD = dyn_cast_or_null<VarDecl>(D);
  if (!VD)
    return;
  ASTContext &C = P.Actions.Context;
  VD->setImplicit();
  VD->addAttr(UnusedAttr::CreateImplicit(C));
  VD->addAttr(TIStaticBlockAttr::CreateImplicit(
      C, /*Runner=*/VD->isStaticDataMember()));
  if (!VD->isStaticDataMember())
    return;
  VD->addAttr(UsedAttr::CreateImplicit(C));
  // Its function, declared just before it.
  for (NamedDecl *Fn :
       VD->getDeclContext()->lookup(std::exchange(StaticBlockFunction, nullptr))) {
    Fn->setImplicit();
    Fn->addAttr(TIStaticBlockAttr::CreateImplicit(C, /*Runner=*/false));
  }
}

bool TokenInjectionParser::atModuleOrImportDeclaration() {
  if (P.Tok.isOneOf(tok::kw_module, tok::kw_import))
    return true;
  if (P.Tok.is(tok::kw_export))
    return P.NextToken().isOneOf(tok::kw_module, tok::kw_import) ||
           (P.NextToken().is(tok::identifier) &&
            P.getModuleKeywordAfterVersionWords(1) != tok::unknown);
  return P.Tok.is(tok::identifier) &&
         P.getModuleKeywordAfterVersionWords(0) != tok::unknown;
}

std::optional<Parser::DeclGroupPtrTy>
TokenInjectionParser::parseAtExternalDeclaration(
    ParsedAttributes &Attrs, ParsedAttributes &DeclSpecAttrs,
    ParsingDeclSpec *DS) {
  // What raw-token macro calls leave may be the end of the file or of the
  // enclosing braces (a namespace, a linkage specification, an export
  // block), or, at the end of a header of a global module fragment, the
  // module declaration: an empty expansion, what queue_resume_at removed.
  // There is no declaration here then, and the caller goes on.
  bool Spliced = false;
  while (trySpliceMacroCall(MacroCallSite::Declaration))
    Spliced = true;
  if (Spliced) {
    bool AtTop = P.Actions.CurContext->isTranslationUnit();
    if (P.Tok.is(tok::eof) || (P.Tok.is(tok::r_brace) && !AtTop) ||
        (AtTop && atModuleOrImportDeclaration()))
      return Parser::DeclGroupPtrTy();
  }

  // A static block: the declaration of its variable.
  switch (tryEnterStaticBlock(StaticBlockSite::Namespace)) {
  case StaticBlock::None:
    return std::nullopt;
  case StaticBlock::Dropped:
    return Parser::DeclGroupPtrTy();
  case StaticBlock::Entered: {
    Parser::DeclGroupPtrTy G =
        P.ParseExternalDeclaration(Attrs, DeclSpecAttrs, DS);
    if (G && G.get().isSingleDecl())
      finishStaticBlock(G.get().getSingleDecl());
    return G;
  }
  }
  llvm_unreachable("unknown result of tryEnterStaticBlock");
}

void TokenInjectionParser::defineInBlock(const TokenSequence *Seq,
                                         SourceLocation Site) {
  SmallVector<Token, 32> Toks(Seq->tokens());
  P.PP.relocateInjectedTokens(Toks, SourceRange(Site),
                              SrcMgr::ExpansionKind::Injection);
  // In the scope of the block, which the parser is in.
  InjectionContext Ctx;
  Ctx.Loc = Site;
  Ctx.Context = P.Actions.CurContext;
  Ctx.Owner = cast<Decl>(P.Actions.CurContext);
  Ctx.InPlace = true;
  Ctx.TemplateDepth = P.TemplateParameterDepth;
  InjectedResult Result;
  ParseInjected(InjectedPosition::StatementSeq, Toks, Ctx, Result);
  BlockStatements.append(Result.Stmts.begin(), Result.Stmts.end());
}

/// The declaration of the namespace \p NS that injected tokens become
/// members of. A declaration belongs to the module unit its namespace block
/// belongs to, so when no block of NS is in the current module unit (NS was
/// declared in the global module fragment, or is imported), the namespace is
/// reopened here, as `namespace N {` written at the injection would: only
/// then can the tokens export. Nor is a block written `export namespace N`
/// reused unless the parser is in it: its members are exported, and injected
/// tokens are only if written with export.
static NamespaceDecl *reopenInCurrentModule(Sema &S, NamespaceDecl *NS,
                                            SourceLocation Loc) {
  Module *Current = S.getCurrentModule();
  if (!Current || !Current->isNamedModule())
    return NS;
  auto IsOpen = [&](const NamespaceDecl *R) {
    for (const DeclContext *C = S.CurContext; C; C = C->getLexicalParent())
      if (C == R)
        return true;
    return false;
  };
  for (NamespaceDecl *R = NS->getMostRecentDecl(); R; R = R->getPreviousDecl())
    if (R->getOwningModule() == Current &&
        (R->getModuleOwnershipKind() !=
             Decl::ModuleOwnershipKind::VisibleWhenImported ||
         IsOpen(R)))
      return R;
  DeclContext *Parent = NS->getDeclContext();
  if (auto *Outer = dyn_cast<NamespaceDecl>(Parent))
    Parent = reopenInCurrentModule(S, Outer, Loc);
  else
    Parent = S.Context.getTranslationUnitDecl();
  NamespaceDecl *New = NamespaceDecl::Create(
      S.Context, Parent, NS->isInline(), Loc, Loc, NS->getIdentifier(),
      NS->getMostRecentDecl(), /*Nested=*/false);
  Parent->addDecl(New);
  return New;
}

bool TokenInjectionParser::beginInjection(Decl *Target,
                                          const TokenSequence *Seq,
                                          SourceRange Site,
                                          SmallVectorImpl<Token> &Toks,
                                          SrcMgr::ExpansionKind Kind,
                                          unsigned Depth,
                                          SourceLocation Call) {
  if (Seq->empty())
    return false;
  Toks.assign(Seq->tokens().begin(), Seq->tokens().end());
  // The site is a point: tokens written in the arguments of
  // the call, a literal passed to it, are injected tokens too, not macro
  // call arguments that keep their place.
  P.PP.relocateInjectedTokens(Toks, SourceRange(Site.getBegin()), Kind);
  // -fdump-lang-class-final: who queued them is the call, not the site.
  if (Call.isValid())
    if (TokenInjectionDump *Dump =
            P.Actions.TokenInjection().getClassFinalDump()) {
      const SourceManager &SM = P.PP.getSourceManager();
      for (const Token &T : Toks)
        if (T.getLocation().isMacroID())
          Dump->noteExpansionCall(SM.getFileID(T.getLocation()), Call);
    }
  if (Depth) {
    const SourceManager &SM = P.PP.getSourceManager();
    for (const Token &T : Toks)
      if (T.getLocation().isMacroID())
        InjectionDepths.try_emplace(SM.getFileID(T.getLocation()), Depth);
  }
  if (!Target)
    return true;
  // Of the tokens is_well_formed checks, nothing remains; what a
  // block or a macro in them queues into another scope is dropped.
  if (CheckingWellFormed)
    return false;
  InjectionContext Ctx;
  Ctx.Loc = Site.getBegin();
  // Into a class from anywhere: right after the member being
  // read while it is being defined, as an addition once it is complete.
  if (auto *RD = dyn_cast<CXXRecordDecl>(Target)) {
    P.Actions.OpenEntity().injectFromOutside(RD, Toks, Ctx.Loc);
    return false;
  }
  // Into a namespace: at its scope, whatever the scope of the block. At an
  // instantiation of a template of another module, attached to that module.
  Ctx.AttachTo = P.Actions.TokenInjection().instantiationModule(
      Decl::castFromDeclContext(P.Actions.CurContext));
  Ctx.Context = Decl::castToDeclContext(Target);
  Ctx.Owner = Target;
  InjectedResult Result;
  ParseInjected(InjectedPosition::DeclarationSeq, Toks, Ctx, Result);
  exportInjectedNamespaces(Ctx.Context);
  return false;
}

void TokenInjectionParser::exportInjectedNamespaces(DeclContext *Target) {
  // A namespace that contains an exported declaration is exported
  // ([module.interface]). Sema exports it when its definition ends; one that
  // tokens were injected into from outside has no end there: it is
  // exported now, unless its definition is still open where the parser is.
  Sema &S = P.Actions;
  for (DeclContext *DC = Target; DC && DC->isNamespace();
       DC = DC->getParent()) {
    auto *NS = cast<NamespaceDecl>(DC);
    if (!S.DeferredExportedNamespaces.count(NS))
      continue;
    NamespaceDecl *Open = nullptr;
    for (DeclContext *C = S.CurContext; C && !Open; C = C->getLexicalParent())
      if (auto *CN = dyn_cast<NamespaceDecl>(C);
          CN && CN->getFirstDecl() == NS->getFirstDecl())
        Open = CN;
    if (Open) {
      // Exported when that definition ends.
      S.DeferredExportedNamespaces.insert(Open);
      continue;
    }
    S.DeferredExportedNamespaces.erase(NS);
    NS->setModuleOwnershipKind(Decl::ModuleOwnershipKind::VisibleWhenImported);
  }
}

void TokenInjectionParser::InjectAtInstantiation(
    Decl *Target, const TokenSequence *Seq, SourceRange Site,
    const InjectionSite &At, AccessSpecifier &Access,
    llvm::function_ref<void(ArrayRef<Stmt *>)> OnStatement) {
  SmallVector<Token, 32> Toks;
  if (!beginInjection(Target, Seq, Site, Toks))
    return;
  // Names are looked up from the definition of the template.
  std::optional<SemaTokenInjection::LookupMarkScope> Mark;
  if (At.LookupMark)
    Mark.emplace(P.Actions.TokenInjection(), At.LookupMark);
  // Not in place: the parser is somewhere else (or the instantiation runs at
  // the end of the translation unit). The site's frames bind the template
  // parameters and name the locals at the block.
  InjectionContext Ctx(At);
  Ctx.Loc = Site.getBegin();
  InjectedResult Result;
  if (auto *RD = dyn_cast<CXXRecordDecl>(At.Context)) {
    // Members of the specialization being instantiated; their late-parsed
    // parts are parsed at its completion (LatePartsMode::AtCompletion).
    Ctx.Owner = RD;
    Ctx.OpenClass = P.Actions.OpenEntity().getOpenClass(RD);
    Ctx.Access = Access;
    ParseInjected(InjectedPosition::MemberSpecification, Toks, Ctx, Result);
    Access = Result.Access;
    return;
  }
  assert(At.Context->isFunctionOrMethod() &&
         "consteval blocks are instantiated in classes and functions");
  Ctx.OnStatement = OnStatement;
  ParseInjected(InjectedPosition::StatementSeq, Toks, Ctx, Result);
}

ExprResult TokenInjectionParser::InjectExpressionAtInstantiation(
    const TokenSequence *Seq, SourceRange Site, const InjectionSite &At,
    const FunctionDecl *OperatorMacro) {
  // No tokens are not an expression.
  if (OperatorMacro && Seq->empty()) {
    P.Actions.Diag(At.Loc, diag::err_ti_operator_expansion_not_expression)
        << OperatorMacro;
    return ExprError();
  }
  SmallVector<Token, 32> Toks;
  if (!beginInjection(/*Target=*/nullptr, Seq, Site, Toks))
    return ExprError();
  InjectionContext Ctx(At);
  Ctx.OperatorMacro = OperatorMacro;
  Ctx.OperatorLoc = At.Loc;
  Ctx.Loc = Site.getBegin();
  InjectedResult Result;
  if (!ParseInjected(InjectedPosition::Expression, Toks, Ctx, Result))
    return ExprError();
  return Result.Expr;
}

bool TokenInjectionParser::onDeferrableClassEnd(Decl *TagDecl) { return false; }

/// The kind of the token \p K after \p I in \p Toks (eof past the end).
static tok::TokenKind kindAfter(ArrayRef<Token> Toks, size_t I, size_t K) {
  return I + K < Toks.size() ? Toks[I + K].getKind() : tok::eof;
}

/// The kind of the token \p K before \p I in \p Toks (unknown before the
/// start).
static tok::TokenKind kindBefore(ArrayRef<Token> Toks, size_t I, size_t K) {
  return I >= K ? Toks[I - K].getKind() : tok::unknown;
}

/// Whether '!' and the bracket of a call follow \p I (the three bracket
/// forms are the same).
static bool callBracketFollows(ArrayRef<Token> Toks, size_t I) {
  return kindAfter(Toks, I, 1) == tok::exclaim &&
         (kindAfter(Toks, I, 2) == tok::l_paren ||
          kindAfter(Toks, I, 2) == tok::l_square ||
          kindAfter(Toks, I, 2) == tok::l_brace);
}

/// The index of the '}' that ends the token sequence literal whose '{' is
/// after \p I, or Toks.size().
static size_t tokenSequenceLiteralEnd(ArrayRef<Token> Toks, size_t I) {
  unsigned Depth = 0;
  for (++I; I != Toks.size(); ++I) {
    if (Toks[I].is(tok::l_brace))
      ++Depth;
    else if (Toks[I].is(tok::r_brace) && --Depth == 0)
      break;
  }
  return I;
}

/// Whether the identifier at \p I makes code that uses it wait for the
/// instantiation: a name spelled like a macro declared without '!' (not
/// after '::', '.' or '->': T::X alone does not), a call, or a native
/// function, qualified or not (each instantiation runs its own call).
static bool identifierUsesMacros(ArrayRef<Token> Toks, size_t I) {
  const IdentifierInfo *II = Toks[I].getIdentifierInfo();
  if (II->isTIPlainMacro() &&
      !(I && Toks[I - 1].isOneOf(tok::coloncolon, tok::period, tok::arrow)))
    return true;
  return callBracketFollows(Toks, I) || II->isTINativeFunction();
}

/// Whether the 'consteval' or 'static' at \p I opens a block: followed by
/// '{', not in 'if consteval {' or 'if !consteval {' (a statement), and not a
/// specifier of a lambda ('[](int x) static {': after its parameters,
/// another specifier, or its introducer).
static bool opensBlock(ArrayRef<Token> Toks, size_t I) {
  tok::TokenKind Prev = kindBefore(Toks, I, 1);
  if (Toks[I].is(tok::kw_consteval) &&
      (Prev == tok::kw_if ||
       (Prev == tok::exclaim && kindBefore(Toks, I, 2) == tok::kw_if)))
    return false;
  if (Prev == tok::r_paren || Prev == tok::kw_constexpr ||
      Prev == tok::kw_consteval || Prev == tok::kw_static ||
      Prev == tok::kw_mutable ||
      (Prev == tok::r_square && kindBefore(Toks, I, 2) != tok::r_square))
    return false;
  return kindAfter(Toks, I, 1) == tok::l_brace;
}

bool TokenInjectionParser::templateBodyUsesMacros(ArrayRef<Token> Toks) {
  for (size_t I = 0, N = Toks.size(); I != N; ++I) {
    switch (Toks[I].getKind()) {
    case tok::caretcaret:
      // A token sequence literal: its tokens are not calls.
      if (kindAfter(Toks, I, 1) == tok::l_brace) {
        I = tokenSequenceLiteralEnd(Toks, I);
        if (I == N)
          return false;
      }
      break;
    case tok::identifier:
      if (identifierUsesMacros(Toks, I))
        return true;
      break;
    case tok::greater:
    case tok::greatergreater:
      // The end of the template arguments of a macro template
      // (name<T>!(...)); also a comparison with a negation, which is read
      // the same when kept.
      if (callBracketFollows(Toks, I))
        return true;
      break;
    case tok::kw_consteval:
    case tok::kw_static:
      if (opensBlock(Toks, I))
        return true;
      break;
    case tok::at:
      return true;
    default:
      break;
    }
  }
  return false;
}

TokenInjectionParser::StoredBody
TokenInjectionParser::storeTemplateBody(CachedTokens &Toks, Scope *SiteScope) {
  bool Suspended = P.PP.suspendTIPlainMacros(true);
  P.LexTemplateFunctionForLateParsing(Toks);
  P.PP.suspendTIPlainMacros(Suspended);
  if (templateBodyUsesMacros(Toks))
    return StoredBody::Kept;
  // Put back, owned by the preprocessor (\p Toks may not outlive them). An
  // as-if read ends at an eof that marks the end of the body.
  bool AsIf = P.getLangOpts().RelaxedDependentNames &&
              !P.getLangOpts().DelayedTemplateParsing && !Toks.empty();
  size_t N = Toks.size() + 1 + AsIf;
  auto Back = std::make_unique<Token[]>(N);
  llvm::copy(Toks, Back.get());
  if (AsIf) {
    auto E = std::make_unique<AsIfBody>();
    E->Toks = Toks;
    E->Site = P.Actions.TokenInjection().captureWaitingSite(
        SiteScope, P.Actions.CurContext, P.TemplateParameterDepth,
        Toks.front().getLocation());
    E->Parse = InnermostParse;
    Back[Toks.size()] = Token::createEof(Toks.back().getEndLoc(), E.get());
    AsIfBodies.push_back(std::move(E));
  }
  Back[N - 1] = P.Tok;
  P.PP.EnterTokenStream(std::move(Back), N, /*DisableMacroExpansion=*/true,
                        /*IsReinject=*/true);
  P.ConsumeAnyToken(/*ConsumeCodeCompletionTok=*/true);
  Toks.clear();
  return AsIf ? StoredBody::AsIf : StoredBody::Parsed;
}

ExprResult TokenInjectionParser::keepTemplateExpression(KeptExpression Part) {
  if (P.Tok.is(tok::l_brace))
    return ExprResult();
  CachedTokens Toks;
  bool Suspended = P.PP.suspendTIPlainMacros(true);
  switch (Part) {
  case KeptExpression::DefaultArgument:
    P.ConsumeAndStoreInitializer(Toks,
                                 CachedInitKind::DefaultArgument);
    break;
  case KeptExpression::Initializer:
    P.ConsumeAndStoreInitializer(Toks,
                                 CachedInitKind::DefaultInitializer);
    break;
  case KeptExpression::Noexcept:
    P.ConsumeAndStoreUntil(tok::r_paren, Toks, /*StopAtSemi=*/true,
                           /*ConsumeFinalToken=*/false);
    break;
  }
  P.PP.suspendTIPlainMacros(Suspended);
  if (!Toks.empty() && templateBodyUsesMacros(Toks)) {
    SemaTokenInjection &TI = P.Actions.TokenInjection();
    return TI.BuildKeptTemplateExpression(
        TI.captureWaitingSite(P.getCurScope(), P.Actions.CurContext,
                              P.TemplateParameterDepth,
                              Toks.front().getLocation()),
        Toks);
  }
  // Put back, owned by the preprocessor.
  enterTokensBeforeCurrent(Toks);
  return ExprResult();
}

/// The class of \p TagDecl (a class template is given as the template), if
/// its member list may be kept: a class template or partial specialization
/// that is not in another template. (A member class or local class of a
/// template is read with what encloses it.)
static CXXRecordDecl *keptClassCandidate(Decl *TagDecl, SemaTokenInjection &TI) {
  auto *RD = dyn_cast<CXXRecordDecl>(TagDecl);
  if (auto *CTD = dyn_cast<ClassTemplateDecl>(TagDecl))
    RD = CTD->getTemplatedDecl();
  if (!RD || TI.isParsingTemplateCode() || TI.classMembersReadPattern(RD))
    return nullptr;
  // A class template or partial specialization, or a member class of a class
  // template, in its own definition: one inside the class is read with it.
  bool Template = RD->getDescribedClassTemplate() ||
                  isa<ClassTemplatePartialSpecializationDecl>(RD);
  bool InTemplate = RD->getDeclContext()->isDependentContext();
  if (InTemplate ? !RD->isOutOfLine() || !RD->getDeclContext()->isRecord()
                 : !Template)
    return nullptr;
  return RD;
}

bool TokenInjectionParser::keepClassBases(Decl *TagDecl) {
  SemaTokenInjection &TI = P.Actions.TokenInjection();
  CXXRecordDecl *RD = keptClassCandidate(TagDecl, TI);
  if (!RD)
    return false;
  CachedTokens Toks;
  bool Suspended = P.PP.suspendTIPlainMacros(true);
  P.ConsumeAndStoreUntil(tok::l_brace, Toks, /*StopAtSemi=*/true,
                         /*ConsumeFinalToken=*/false);
  P.PP.suspendTIPlainMacros(Suspended);
  if (P.Tok.is(tok::l_brace) && templateBodyUsesMacros(Toks)) {
    KeptBasesOf = RD;
    KeptBases = std::move(Toks);
    return true;
  }
  // Put back, owned by the preprocessor.
  enterTokensBeforeCurrent(Toks);
  return false;
}

CXXRecordDecl *TokenInjectionParser::keptOutOfClassTarget(
    const CXXScopeSpec &SS, const Parser::ParsedTemplateInfo &TemplateInfo) {
  if (TemplateInfo.Kind != ParsedTemplateKind::Template ||
      SS.isEmpty() || !TemplateInfo.TemplateParams ||
      TemplateInfo.TemplateParams->empty())
    return nullptr;
  Sema &S = P.Actions;
  SemaTokenInjection &TI = S.TokenInjection();
  auto *RD = dyn_cast_or_null<CXXRecordDecl>(
      S.computeDeclContext(SS, /*EnteringContext=*/true));
  if (!RD || !RD->hasAttr<TIKeptMembersAttr>() || TI.isParsingTemplateCode() ||
      TI.classMembersReadPattern(RD))
    return nullptr;
  return RD;
}

void TokenInjectionParser::keepOutOfClass(
    CXXRecordDecl *RD, const Parser::ParsedTemplateInfo &TemplateInfo,
    ArrayRef<Token> Tail) {
  Sema &S = P.Actions;
  SemaTokenInjection &TI = S.TokenInjection();
  // The tokens as the parser received them, from 'template' to the last one
  // consumed, then Tail.
  const TokenRecorder *Rec = TI.getTokenRecorder();
  SourceLocation Begin = TemplateInfo.TemplateParams->front()->getTemplateLoc();
  std::optional<unsigned> First = Rec->find(Begin);
  assert(First && "the tokens were recorded");
  // Up to the first occurrence of the last token consumed (a lookahead may
  // have recorded what follows it already).
  ArrayRef<Token> All = Rec->tokens();
  unsigned Last = *First;
  while (All[Last].getLocation() != P.PrevTokLocation)
    ++Last;
  CachedTokens Toks(All.begin() + *First, All.begin() + Last + 1);
  Toks.append(Tail.begin(), Tail.end());
  // The site: the namespace, outside the template head the tokens hold.
  Scope *Sc = P.getCurScope();
  while (Sc && (Sc->isTemplateParamScope() || !Sc->getEntity() ||
                !Sc->getEntity()->isFileContext()))
    Sc = Sc->getParent();
  DeclContext *NS = S.CurContext;
  while (!NS->isFileContext())
    NS = NS->getParent();
  ExprResult Kept = TI.BuildKeptTemplateExpression(
      TI.captureWaitingSite(Sc, NS, /*TemplateDepth=*/0, Begin), Toks);
  RD->addAttr(TIKeptOutOfClassAttr::CreateImplicit(S.Context, Kept.get(),
                                                   Begin));
  TI.readOutOfClassDefinitionForExisting(RD, Kept.get());
}

bool TokenInjectionParser::keepOutOfClassDefinition(
    Declarator &D, const Parser::ParsedTemplateInfo &TemplateInfo) {
  CXXRecordDecl *RD = keptOutOfClassTarget(D.getCXXScopeSpec(), TemplateInfo);
  if (!RD)
    return false;
  // The body is lexed (macros declared without a bang not expanded); all
  // of it is recorded.
  CachedTokens Body;
  bool Suspended = P.PP.suspendTIPlainMacros(true);
  P.LexTemplateFunctionForLateParsing(Body);
  P.PP.suspendTIPlainMacros(Suspended);
  keepOutOfClass(RD, TemplateInfo, {});
  return true;
}

bool TokenInjectionParser::keepOutOfClassVariable(
    Declarator &D, const Parser::ParsedTemplateInfo &TemplateInfo) {
  CXXRecordDecl *RD = keptOutOfClassTarget(D.getCXXScopeSpec(), TemplateInfo);
  if (!RD)
    return false;
  // Up to and including the ';' (the initializer read with the class).
  bool Suspended = P.PP.suspendTIPlainMacros(true);
  P.SkipUntil(tok::semi);
  P.PP.suspendTIPlainMacros(Suspended);
  keepOutOfClass(RD, TemplateInfo, {});
  return true;
}

bool TokenInjectionParser::keepOutOfClassClass(
    const CXXScopeSpec &SS, const Parser::ParsedTemplateInfo &TemplateInfo) {
  CXXRecordDecl *RD = keptOutOfClassTarget(SS, TemplateInfo);
  if (!RD)
    return false;
  // Up to and including the closing '}', then a ';' (what follows is left
  // to the declaration being parsed).
  bool Suspended = P.PP.suspendTIPlainMacros(true);
  P.SkipUntil(tok::l_brace, Parser::StopAtSemi | Parser::StopBeforeMatch);
  if (P.Tok.is(tok::l_brace)) {
    P.ConsumeBrace();
    P.SkipUntil(tok::r_brace);
  }
  P.PP.suspendTIPlainMacros(Suspended);
  Token Semi;
  Semi.startToken();
  Semi.setKind(tok::semi);
  Semi.setLocation(P.PrevTokLocation);
  keepOutOfClass(RD, TemplateInfo, Semi);
  return true;
}

void TokenInjectionParser::takePatternBases(CXXRecordDecl *RD,
                                            const CXXRecordDecl *Pattern) {
  // Bases read with the member list have been parsed.
  if (Pattern->getAttr<TIKeptMembersAttr>()->getBases())
    return;
  // The read of a kept member list: the bases are those of the pattern,
  // read at the definition.
  Sema &S = P.Actions;
  SmallVector<CXXBaseSpecifier *, 4> Bases;
  for (const CXXBaseSpecifier &B : Pattern->bases())
    Bases.push_back(new (S.Context) CXXBaseSpecifier(B));
  S.AttachBaseSpecifiers(RD, Bases);
}

void TokenInjectionParser::keepMemberList(Decl *TagDecl, CXXRecordDecl *RD,
                                          ArrayRef<Token> Toks,
                                          bool BasesKept) {
  Sema &S = P.Actions;
  SemaTokenInjection &TI = S.TokenInjection();
  InjectionSite Site = TI.captureWaitingSite(
      P.getCurScope(), RD, P.TemplateParameterDepth, P.Tok.getLocation());
  // An empty list is kept as no tokens.
  ExprResult Kept = TI.BuildKeptTemplateExpression(Site, Toks);
  Expr *Bases = nullptr;
  if (BasesKept) {
    Bases = TI.BuildKeptTemplateExpression(Site, KeptBases).get();
    KeptBasesOf = nullptr;
    KeptBases.clear();
  }
  // Deduction guides come from the primary template only.
  SmallVector<SemaTokenInjection::OnceExpansion, 2> Once;
  if (RD->getDescribedClassTemplate())
    readKeptConstructors(TagDecl, RD, Toks, Once);
  SmallVector<Expr *, 2> OnceExprs;
  for (const SemaTokenInjection::OnceExpansion &O : Once)
    OnceExprs.push_back(TI.BuildOnceExpansion(Site, O));
  RD->addAttr(TIKeptMembersAttr::CreateImplicit(
      S.Context, Kept.get(), Bases, OnceExprs.data(), OnceExprs.size(),
      RD->getLocation()));
}

bool TokenInjectionParser::omitsDependentTemplateKeyword(ArrayRef<Token> Toks) {
  for (size_t I = 0, N = Toks.size(); I + 3 < N; ++I) {
    if (Toks[I].isNot(tok::identifier) || Toks[I + 1].isNot(tok::coloncolon) ||
        (I && Toks[I - 1].isOneOf(tok::coloncolon, tok::period, tok::arrow)))
      continue;
    NamedDecl *First = P.Actions.LookupSingleName(
        P.getCurScope(), Toks[I].getIdentifierInfo(), Toks[I].getLocation(),
        Sema::LookupOrdinaryName);
    if (!isa_and_nonnull<TemplateTypeParmDecl>(First))
      continue;
    // Each component '::' 'template'_opt name: one followed by '<' without
    // 'template' names a member template of an unknown specialization.
    for (size_t J = I + 1; J + 2 < N && Toks[J].is(tok::coloncolon); J += 2) {
      bool Keyword = Toks[J + 1].is(tok::kw_template);
      if (Keyword)
        ++J;
      if (Toks[J + 1].isNot(tok::identifier))
        break;
      if (!Keyword && Toks[J + 2].is(tok::less))
        return true;
    }
  }
  return false;
}

bool TokenInjectionParser::keepClassMembers(Decl *TagDecl) {
  // The class of a class template is given as the template.
  auto *RD = dyn_cast<CXXRecordDecl>(TagDecl);
  if (auto *CTD = dyn_cast<ClassTemplateDecl>(TagDecl))
    RD = CTD->getTemplatedDecl();
  if (!RD)
    return false;
  Sema &S = P.Actions;
  SemaTokenInjection &TI = S.TokenInjection();
  if (CXXRecordDecl *Pattern = TI.classMembersReadPattern(RD)) {
    takePatternBases(RD, Pattern);
    return false;
  }
  if (!keptClassCandidate(TagDecl, TI))
    return false;
  bool BasesKept = KeptBasesOf == RD;
  CachedTokens Toks;
  bool Suspended = P.PP.suspendTIPlainMacros(true);
  P.ConsumeAndStoreUntil(tok::r_brace, Toks, /*StopAtSemi=*/false,
                         /*ConsumeFinalToken=*/false);
  P.PP.suspendTIPlainMacros(Suspended);
  if (BasesKept || (!Toks.empty() && (templateBodyUsesMacros(Toks) ||
                                      (P.getLangOpts().RelaxedDependentNames &&
                                       omitsDependentTemplateKeyword(Toks))))) {
    keepMemberList(TagDecl, RD, Toks, BasesKept);
    return true;
  }
  // Put back, owned by the preprocessor.
  enterTokensBeforeCurrent(Toks);
  return false;
}

bool TokenInjectionParser::DropAsIfBody() {
  if (AsIfBodies.empty() || AsIfBodies.back()->Parse != InnermostParse)
    return false;
  AsIfBody &E = *AsIfBodies.back();
  if (!E.Dropped) {
    E.Dropped = true;
    E.WasSuppressed = P.Diags.getSuppressAllDiagnostics();
    P.Diags.setSuppressAllDiagnostics(true);
  }
  return true;
}

void TokenInjectionParser::skipDroppedAsIfBody() {
  // Not while the parser may backtrack: the tokens skipped would come back.
  if (AsIfBodies.empty() || !AsIfBodies.back()->Dropped ||
      AsIfBodies.back()->Parse != InnermostParse || P.PP.isBacktrackEnabled())
    return;
  const AsIfBody *E = AsIfBodies.back().get();
  while (!(P.Tok.is(tok::eof) && P.Tok.getEofData() == E))
    P.ConsumeAnyToken();
}

void TokenInjectionParser::checkOmittedTypename() {
  if (AsIfBodies.empty() || AsIfBodies.back()->Dropped ||
      AsIfBodies.back()->Parse != InnermostParse || P.Tok.isNot(tok::identifier))
    return;
  // T :: name (:: name)* [<...>] followed by a declarator: '*', '&' or '&&'
  // and a name, or a name.
  unsigned K = 0;
  if (P.GetLookAheadToken(1).isNot(tok::coloncolon))
    return;
  while (P.GetLookAheadToken(K + 1).is(tok::coloncolon) &&
         P.GetLookAheadToken(K + 2).is(tok::identifier))
    K += 2;
  if (!K)
    return;
  // A template argument list: to its '>', by brackets (a '>' in parentheses
  // does not close it; '>>' closes two).
  if (P.GetLookAheadToken(K + 1).is(tok::less)) {
    unsigned Angles = 0, Parens = 0;
    for (unsigned I = K + 1;; ++I) {
      const Token &T = P.GetLookAheadToken(I);
      if (T.isOneOf(tok::eof, tok::semi, tok::l_brace, tok::r_brace))
        return;
      if (T.isOneOf(tok::l_paren, tok::l_square))
        ++Parens;
      else if (T.isOneOf(tok::r_paren, tok::r_square) && Parens)
        --Parens;
      else if (Parens)
        continue;
      else if (T.is(tok::less))
        ++Angles;
      else if (T.is(tok::greater) || T.is(tok::greatergreater)) {
        unsigned Closed = T.is(tok::greater) ? 1 : 2;
        if (Closed >= Angles) {
          if (Closed > Angles)
            return;
          K = I;
          break;
        }
        Angles -= Closed;
      }
    }
  }
  const Token &After = P.GetLookAheadToken(K + 1);
  bool Declarator =
      After.is(tok::identifier) ||
      (After.isOneOf(tok::star, tok::amp, tok::ampamp) &&
       P.GetLookAheadToken(K + 2).is(tok::identifier));
  if (!Declarator)
    return;
  NamedDecl *First = P.Actions.LookupSingleName(
      P.getCurScope(), P.Tok.getIdentifierInfo(), P.Tok.getLocation(),
      Sema::LookupOrdinaryName);
  if (isa_and_nonnull<TemplateTypeParmDecl>(First))
    DropAsIfBody();
}

std::unique_ptr<TokenInjectionParser::AsIfBody>
TokenInjectionParser::endAsIfBody() {
  std::unique_ptr<AsIfBody> E = AsIfBodies.pop_back_val();
  while (!(P.Tok.is(tok::eof) && P.Tok.getEofData() == E.get()))
    P.ConsumeAnyToken();
  P.ConsumeAnyToken();
  if (!E->Dropped)
    return nullptr;
  P.Diags.setSuppressAllDiagnostics(E->WasSuppressed);
  return E;
}

/// What a dropped read declared in \p FD (its parameters and locals) is
/// removed: \p FD is as if its body had been kept at the definition.
static void removeReadDecls(FunctionDecl *FD) {
  SmallVector<Decl *, 8> Made(FD->decls_begin(), FD->decls_end());
  for (Decl *D : llvm::reverse(Made))
    FD->removeDecl(D);
}

void TokenInjectionParser::finishAsIfBody(Decl *D) {
  std::unique_ptr<AsIfBody> E = endAsIfBody();
  FunctionDecl *FD = D ? D->getAsFunction() : nullptr;
  if (!E || !FD)
    return;
  removeReadDecls(FD);
  E->Site.Context = FD;
  FD->setBody(P.Actions.TokenInjection().BuildKeptTemplateBody(E->Site, E->Toks));
}

void TokenInjectionParser::keepTemplateBody(FunctionDecl *FD,
                                            CachedTokens &Toks, Scope *S) {
  SemaTokenInjection &TI = P.Actions.TokenInjection();
  InjectionSite Site = TI.captureWaitingSite(S, FD, P.TemplateParameterDepth,
                                             Toks.front().getLocation());
  FD->setBody(TI.BuildKeptTemplateBody(Site, Toks));
  // Code completion in the body: it is reached where an instantiation reads
  // the body, else at the end of the translation unit (completeInKeptBody).
  if (llvm::any_of(Toks,
                   [](const Token &T) { return T.is(tok::code_completion); }))
    TI.noteCompletionBody(FD, std::move(Site));
}

namespace {
/// A constructor declaration found in a kept member list: its tokens
/// [Begin, End) and the access in effect there.
struct KeptConstructor {
  size_t Begin, Name, End;
  AccessSpecifier Access;
};
} // namespace

namespace {
/// Walks a member list kept as tokens for the constructor declarations at its
/// top level (findKeptConstructors).
class KeptConstructorFinder {
public:
  KeptConstructorFinder(ArrayRef<Token> Toks, const IdentifierInfo *Name)
      : Toks(Toks), N(Toks.size()), Name(Name) {}

  void find(AccessSpecifier AS, SmallVectorImpl<KeptConstructor> &Out) {
    bool AtStart = true;
    for (size_t I = 0; I < N;) {
      if (AtStart) {
        AtStart = false;
        if (std::optional<AccessSpecifier> Access = accessSpecifierAt(I)) {
          AS = *Access;
          I += 2;
          AtStart = true;
          continue;
        }
        size_t J = afterDeclarationPrefix(I);
        if (is(J, tok::identifier) && Toks[J].getIdentifierInfo() == Name &&
            is(J + 1, tok::l_paren)) {
          size_t E = constructorDeclaratorEnd(J);
          Out.push_back({I, J, E, AS});
          I = E;
          continue;
        }
      }
      I = afterItemToken(I, AtStart);
    }
  }

private:
  bool is(size_t I, tok::TokenKind K) const { return I < N && Toks[I].is(K); }

  /// The index after the bracket group that starts at \p I.
  size_t afterGroup(size_t I) const {
    tok::TokenKind Open = Toks[I].getKind();
    tok::TokenKind Close = Open == tok::l_paren    ? tok::r_paren
                           : Open == tok::l_square ? tok::r_square
                                                   : tok::r_brace;
    unsigned Depth = 0;
    for (; I != N; ++I) {
      if (Toks[I].is(Open))
        ++Depth;
      else if (Toks[I].is(Close) && --Depth == 0)
        return I + 1;
    }
    return N;
  }

  /// The index after the template argument list whose '<' is at \p I.
  size_t afterAngles(size_t I) const {
    unsigned Depth = 0;
    while (I != N) {
      if (isOpenBracket(Toks[I])) {
        I = afterGroup(I);
        continue;
      }
      if (Toks[I].is(tok::less))
        ++Depth;
      else if (Toks[I].is(tok::greater) && --Depth == 0)
        return I + 1;
      else if (Toks[I].is(tok::greatergreater) && Depth <= 2) {
        if (Depth == 1 || (Depth -= 2) == 0)
          return I + 1;
      }
      ++I;
    }
    return N;
  }

  /// The access an access specifier at \p I gives, if there is one.
  std::optional<AccessSpecifier> accessSpecifierAt(size_t I) const {
    if (!Toks[I].isOneOf(tok::kw_public, tok::kw_protected, tok::kw_private) ||
        !is(I + 1, tok::colon))
      return std::nullopt;
    return Toks[I].is(tok::kw_public)      ? AS_public
           : Toks[I].is(tok::kw_protected) ? AS_protected
                                           : AS_private;
  }

  /// The index after what may come before a constructor's name at \p I:
  /// 'explicit', 'constexpr', 'consteval', 'inline', 'template <...>',
  /// attributes and decorators.
  size_t afterDeclarationPrefix(size_t J) const {
    while (J < N) {
      if (Toks[J].isOneOf(tok::kw_constexpr, tok::kw_consteval,
                          tok::kw_inline)) {
        ++J;
      } else if (Toks[J].is(tok::kw_explicit)) {
        J = is(J + 1, tok::l_paren) ? afterGroup(J + 1) : J + 1;
      } else if (Toks[J].is(tok::kw_template) && is(J + 1, tok::less)) {
        J = afterAngles(J + 1);
      } else if (Toks[J].is(tok::l_square) && is(J + 1, tok::l_square)) {
        J = afterGroup(J);
      } else if (Toks[J].is(tok::at)) {
        // A decorator: '@' and a postfix-expression.
        ++J;
        while (is(J, tok::identifier) || is(J, tok::coloncolon))
          ++J;
        if (is(J, tok::less))
          J = afterAngles(J);
        if (is(J, tok::l_paren))
          J = afterGroup(J);
      } else {
        break;
      }
    }
    return J;
  }

  /// The end of the constructor declarator whose name is at \p J: after its
  /// parameters and a trailing noexcept, attributes and requires-clause.
  size_t constructorDeclaratorEnd(size_t J) const {
    size_t E = afterGroup(J + 1);
    while (E < N) {
      if (Toks[E].is(tok::kw_noexcept)) {
        E = is(E + 1, tok::l_paren) ? afterGroup(E + 1) : E + 1;
      } else if (Toks[E].is(tok::l_square) && is(E + 1, tok::l_square)) {
        E = afterGroup(E);
      } else if (Toks[E].is(tok::kw_requires)) {
        for (++E;
             E < N && !Toks[E].isOneOf(tok::colon, tok::l_brace, tok::equal,
                                       tok::semi, tok::kw_try);)
          E = Toks[E].isOneOf(tok::l_paren, tok::l_square) ? afterGroup(E)
                                                           : E + 1;
      } else {
        break;
      }
    }
    return E;
  }

  /// The index after the token (or the group, macro call or block it starts)
  /// at \p I; \p AtStart is set when a declaration may start there.
  size_t afterItemToken(size_t I, bool &AtStart) const {
    const Token &T = Toks[I];
    if (is(I, tok::identifier) && is(I + 1, tok::exclaim) &&
        is(I + 2, tok::l_paren)) {
      AtStart = true;
      return afterGroup(I + 2);
    }
    if (T.is(tok::kw_consteval) && is(I + 1, tok::l_brace)) {
      AtStart = true;
      return afterGroup(I + 1);
    }
    if (T.is(tok::l_brace)) {
      AtStart = true;
      return afterGroup(I);
    }
    if (T.isOneOf(tok::l_paren, tok::l_square))
      return afterGroup(I);
    if (T.is(tok::semi))
      AtStart = true;
    return I + 1;
  }

  ArrayRef<Token> Toks;
  size_t N;
  const IdentifierInfo *Name;
};
} // namespace

/// The constructor declarations at the top level of the member list \p Toks
/// of the class \p Name, the first with the access \p AS. Nothing is
/// expanded. A declaration may start at the start, after ';', after a
/// '{...}' group, after an access specifier, or after a macro call or block
/// (one opaque item).
static void findKeptConstructors(ArrayRef<Token> Toks,
                                 const IdentifierInfo *Name, AccessSpecifier AS,
                                 SmallVectorImpl<KeptConstructor> &Out) {
  KeptConstructorFinder(Toks, Name).find(AS, Out);
}

namespace {
/// The diagnostics of the read of a kept constructor declaration, which are
/// withheld: an error makes the declaration give no guide. An error for a
/// macro call that needs a template parameter is an error of the program:
/// it is kept, with its notes, and reported after the read.
class KeptConstructorDiagnostics final : public DiagnosticConsumer {
public:
  bool Error = false;
  std::vector<StoredDiagnostic> Kept;

  void HandleDiagnostic(DiagnosticsEngine::Level Level,
                        const Diagnostic &Info) override {
    DiagnosticConsumer::HandleDiagnostic(Level, Info);
    if (Level == DiagnosticsEngine::Note) {
      if (LastKept)
        Kept.emplace_back(Level, Info);
      return;
    }
    LastKept = false;
    if (Level < DiagnosticsEngine::Error)
      return;
    Error = true;
    if (Info.getID() == diag::err_ti_macro_expr_dependent) {
      LastKept = true;
      Kept.emplace_back(Level, Info);
    }
  }

private:
  bool LastKept = false;
};
} // namespace

/// Whether the kept constructor declaration \p K has a decorator.
static bool isDecorated(ArrayRef<Token> Toks, const KeptConstructor &K) {
  return llvm::any_of(Toks.slice(K.Begin, K.Name - K.Begin),
                      [](const Token &T) { return T.is(tok::at); });
}

/// The kept constructor declaration \p K as it is shown: from its name to
/// its parameters' end, with a space only between words.
static std::string shownSignature(Preprocessor &PP, ArrayRef<Token> Toks,
                                  const KeptConstructor &K) {
  auto IsWord = [](const Token &T) {
    return T.isAnyIdentifier() || T.isLiteral() ||
           tok::getKeywordSpelling(T.getKind());
  };
  std::string Shown;
  for (size_t I = K.Name; I != K.End; ++I) {
    const Token &T = Toks[I];
    if (T.is(tok::kw_noexcept) || T.is(tok::kw_requires))
      break;
    if (!Shown.empty() && IsWord(T) && IsWord(Toks[I - 1]))
      Shown += ' ';
    Shown += PP.getSpelling(T);
  }
  return Shown;
}

void TokenInjectionParser::enterKeptDeclaration(ArrayRef<Token> Toks,
                                                const void *EndMark) {
  SmallVector<Token, 32> Decl(Toks.begin(), Toks.end());
  Token Semi = punctuatorAt(tok::semi, Decl.back().getEndLoc());
  Decl.push_back(Semi);
  Decl.push_back(Token::createEof(Semi.getLocation(), EndMark));
  enterTokensBeforeCurrent(Decl);
}

Parser::DeclGroupPtrTy TokenInjectionParser::readKeptConstructor(
    Decl *TagDecl, CXXRecordDecl *RD, DeclSpec::TST TagType,
    ArrayRef<Token> Toks, AccessSpecifier AS,
    SmallVectorImpl<SemaTokenInjection::OnceExpansion> &OnceOut) {
  enterKeptDeclaration(Toks, RD);
  // Errors other than those KeptConstructorDiagnostics keeps are withheld:
  // such a declaration gives no guide.
  DiagnosticsEngine &Diags = P.Diags;
  KeptConstructorDiagnostics Withheld;
  DiagnosticConsumer *PrevClient = Diags.getClient();
  std::unique_ptr<DiagnosticConsumer> PrevOwner = Diags.takeClient();
  auto Errors = Diags.getErrorState();
  Diags.setClient(&Withheld, /*ShouldOwnClient=*/false);
  SmallVector<SemaTokenInjection::OnceExpansion, 2> Once;
  P.Actions.TokenInjection().collectOnceExpansions(&Once);
  ParsedAttributes AccessAttrs(P.AttrFactory);
  auto &Late = P.getCurrentClass().LateParsedDeclarations;
  size_t LateBefore = Late.size();
  Parser::DeclGroupPtrTy G = P.ParseCXXClassMemberDeclarationWithPragmas(
      AS, AccessAttrs, TagType, TagDecl);
  while (!(P.Tok.is(tok::eof) && P.Tok.getEofData() == RD))
    P.ConsumeAnyToken();
  P.ConsumeAnyToken();
  // Its default arguments and exception specification, now: the other
  // members are not declared (they come with each read of the member list),
  // so what they name is withheld too, and a guide does not depend on them.
  bool DeclError = Withheld.Error;
  for (size_t I = LateBefore; I != Late.size(); ++I) {
    Late[I]->ParseLexedMethodDeclarations();
    delete Late[I];
  }
  Late.truncate(LateBefore);
  Withheld.Error = DeclError;
  P.Actions.TokenInjection().collectOnceExpansions(nullptr);
  if (!Withheld.Error)
    OnceOut.append(Once.begin(), Once.end());
  if (PrevOwner)
    Diags.setClient(PrevOwner.release(), /*ShouldOwnClient=*/true);
  else
    Diags.setClient(PrevClient, /*ShouldOwnClient=*/false);
  Diags.setErrorState(Errors);
  for (const StoredDiagnostic &D : Withheld.Kept)
    Diags.Report(D);
  if (Withheld.Error && G)
    for (clang::Decl *D : G.get())
      if (D->getDeclContext() == RD)
        RD->removeDecl(D);
  return Withheld.Error ? nullptr : G;
}

void TokenInjectionParser::readKeptConstructors(
    Decl *TagDecl, CXXRecordDecl *RD, ArrayRef<Token> Toks,
    SmallVectorImpl<SemaTokenInjection::OnceExpansion> &OnceOut) {
  SmallVector<KeptConstructor, 4> Found;
  findKeptConstructors(Toks, RD->getIdentifier(),
                       RD->isClass() ? AS_private : AS_public, Found);
  if (Found.empty())
    return;
  DeclSpec::TST TagType = RD->isUnion()    ? DeclSpec::TST_union
                          : RD->isStruct() ? DeclSpec::TST_struct
                                           : DeclSpec::TST_class;
  llvm::SaveAndRestore Reading(ReadingKeptConstructors, true);
  for (const KeptConstructor &K : Found) {
    Parser::DeclGroupPtrTy G = readKeptConstructor(
        TagDecl, RD, TagType, Toks.slice(K.Begin, K.End - K.Begin), K.Access,
        OnceOut);
    // A constructor that gave a guide: each read of the member list must
    // read it as found. One with a decorator may be replaced by it.
    if (!G || isDecorated(Toks, K))
      continue;
    std::string Shown = shownSignature(P.PP, Toks, K);
    for (clang::Decl *D : G.get()) {
      if (auto *FTD = dyn_cast<FunctionTemplateDecl>(D))
        D = FTD->getTemplatedDecl();
      if (isa<CXXConstructorDecl>(D))
        D->addAttr(TIGuideConstructorAttr::CreateImplicit(
            P.Actions.Context, Shown, D->getLocation()));
    }
  }
}

bool TokenInjectionParser::beginAsIfMemberBody(FunctionDecl *FD,
                                               CachedTokens &Toks) {
  if (!P.getLangOpts().RelaxedDependentNames ||
      P.getLangOpts().DelayedTemplateParsing || !FD->isTemplated() ||
      Toks.empty())
    return false;
  auto E = std::make_unique<AsIfBody>();
  E->Toks = Toks;
  E->Site = P.Actions.TokenInjection().captureWaitingSite(
      P.getCurScope(), FD, P.TemplateParameterDepth,
      Toks.front().getLocation());
  E->Parse = InnermostParse;
  Toks.push_back(Token::createEof(Toks.back().getEndLoc(), E.get()));
  AsIfBodies.push_back(std::move(E));
  return true;
}

bool TokenInjectionParser::keepMemberBody(FunctionDecl *FD,
                                          CachedTokens &Toks) {
  if (Toks.empty() || !templateBodyUsesMacros(Toks))
    return false;
  keepTemplateBody(FD, Toks, P.getCurScope());
  // The member was declared as one whose body comes later; the kept body is
  // its definition now (ActOnFinishFunctionBody would clear this).
  FD->setWillHaveBody(false);
  return true;
}

/// Each identifier of the body, macro calls' arguments and
/// receivers included, except one right after '.', '->' or '::' and one the
/// body declares where that declaration is in scope, is looked up here; a
/// variable of an enclosing function is captured, 'this' or a non-static
/// member captures 'this'. The tokens are read again through the parser,
/// from a copy, so that Clang's tentative parse tells a declaration from an
/// expression (at a statement start outside macro calls, in the header of a
/// for, if, while, switch or catch, and in a nested lambda's parameters);
/// the names it declares belong to the block, or to the statement, they are
/// declared in. A statement that starts with a macro call is not one whose
/// names can be told.
void TokenInjectionParser::captureNamedInKeptBody(ArrayRef<Token> Toks) {
  Sema &S = P.Actions;
  sema::LambdaScopeInfo *LSI = S.getCurLambda();
  auto CaptureThis = [&](SourceLocation Loc) {
    if (!S.getCurrentThisType().isNull())
      S.CheckCXXThisCapture(Loc);
  };
  auto Capture = [&](const Token &T, bool Local) {
    if (Local)
      return;
    LookupResult R(S, T.getIdentifierInfo(), T.getLocation(),
                   Sema::LookupOrdinaryName);
    R.suppressDiagnostics();
    if (!S.LookupName(R, P.getCurScope()))
      return;
    NamedDecl *D = R.getRepresentativeDecl()->getUnderlyingDecl();
    if (isa<FieldDecl, IndirectFieldDecl>(D) ||
        (isa<CXXMethodDecl>(D) && !cast<CXXMethodDecl>(D)->isStatic())) {
      CaptureThis(T.getLocation());
      return;
    }
    auto *V = dyn_cast<ValueDecl>(D);
    if (!V || !isa<VarDecl, BindingDecl>(V) ||
        V->getDeclContext() == LSI->CallOperator ||
        !V->getDeclContext()->isFunctionOrMethod())
      return;
    if (auto *VD = dyn_cast<VarDecl>(V); VD && !VD->hasLocalStorage())
      return;
    S.tryCaptureVariable(V, T.getLocation());
  };
  scanKeptBody(Toks, Capture, CaptureThis);
}

/// Whether a name after \p Prev is a member or a qualified name.
static bool followsAccessOrScope(tok::TokenKind Prev) {
  return Prev == tok::period || Prev == tok::arrow || Prev == tok::coloncolon ||
         Prev == tok::annot_cxxscope;
}

/// Walks a function body kept as tokens through the parser, on a copy of the
/// tokens, reporting each use of a name with whether the body declares it
/// there, and each 'this'. Declarations are recognized by Clang's tentative
/// parses; the parser is left where it was.
struct TokenInjectionParser::KeptBodyScanner {
  KeptBodyScanner(Parser &P, ArrayRef<Token> Toks,
                  llvm::function_ref<void(const Token &, bool Local)> Name,
                  llvm::function_ref<void(SourceLocation)> CaptureThis)
      : P(P), Toks(Toks), Name(Name), CaptureThis(CaptureThis) {}

  void run() {
    enterCopy();
    while (!atEnd()) {
      const Token T = P.Tok;
      if (StmtStart && !T.isOneOf(tok::l_brace, tok::r_brace, tok::semi)) {
        scanStatementStart(T);
        continue;
      }
      if (T.isOneOf(tok::kw_for, tok::kw_if, tok::kw_while, tok::kw_switch,
                    tok::kw_catch)) {
        scanHeader(T);
        continue;
      }
      if (opensLambda(T)) {
        Frames.push_back({Frame::Header, Declared.size(), Braces, Parens});
        Frames.back().IsLambda = true;
        Frames.back().Parens = Squares; // the introducer ends at its ']'
      }
      if (scanToken(T))
        continue;
      consume();
    }
    leaveCopy();
  }

private:
  /// What the names declared at a point belong to: a block (until its '}'),
  /// or a statement with a header (for, if, while, switch, catch, a lambda
  /// with parameters) until the end of the statement it controls.
  struct Frame {
    enum { Block, Header, AwaitBody, BodyBlock, BodyStatement } Phase;
    size_t Names;
    unsigned Braces, Parens; // depths at the frame's start
    bool IsIf = false, IsLambda = false;
  };

  /// Reads a copy of the tokens ending in an eof marked as ours, then the
  /// token that was current.
  void enterCopy() {
    size_t N = Toks.size() + 2;
    auto Copy = std::make_unique<Token[]>(N);
    llvm::copy(Toks, Copy.get());
    Copy[N - 2] = Token::createEof(Toks.back().getEndLoc(), &Marker);
    Copy[N - 1] = P.Tok;
    Suspended = P.PP.suspendTIPlainMacros(true);
    P.PP.EnterTokenStream(std::move(Copy), N, /*DisableMacroExpansion=*/true,
                          /*IsReinject=*/true);
    P.ConsumeAnyToken();
  }

  void leaveCopy() {
    P.ConsumeAnyToken();
    P.PP.suspendTIPlainMacros(Suspended);
  }

  bool atEnd() const {
    return P.Tok.is(tok::eof) && P.Tok.getEofData() == &Marker;
  }

  /// Consumes the current token, which becomes the previous one.
  void consume() {
    Prev = P.Tok.getKind();
    P.ConsumeAnyToken();
  }

  void capture(const Token &T) {
    Name(T, llvm::is_contained(Declared, T.getIdentifierInfo()));
  }

  /// The result of \p Try, a tentative parse from the current token. The
  /// tokens are left as they were, not annotated: a name annotated as a
  /// variable is no identifier for a declarator nor for the scan.
  template <typename Fn> auto tentatively(Fn Try) {
    Parser::TentativeParsingAction PA(P, /*Unannotated=*/true);
    auto R = Try();
    PA.Revert();
    return R;
  }

  /// Adds the names that \p Try, a tentative parse from the current token,
  /// declares.
  void declaredBy(llvm::function_ref<void()> Try) {
    Parser::TentativeParsingAction PA(P, /*Unannotated=*/true);
    size_t From = P.TentativelyDeclaredIdentifiers.size();
    Try();
    Declared.append(P.TentativelyDeclaredIdentifiers.begin() + From,
                    P.TentativelyDeclaredIdentifiers.end());
    PA.Revert();
  }

  /// Consumes decl-specifiers as Clang's tentative parse does, up to the
  /// identifier after a type (asking whether that is a decl-specifier would
  /// annotate a declarator-id that names a variable already).
  bool consumeSpecifiers() {
    bool SawType = false;
    while (true) {
      const Token &T = P.Tok;
      if (T.is(tok::identifier) && SawType)
        break;
      if (!T.isOneOf(tok::identifier, tok::annot_typename, tok::annot_cxxscope,
                     tok::coloncolon) &&
          !tok::getKeywordSpelling(T.getKind()))
        break;
      bool Specifier = T.isOneOf(
          tok::kw_const, tok::kw_volatile, tok::kw_static, tok::kw_extern,
          tok::kw_thread_local, tok::kw_constexpr, tok::kw_constinit,
          tok::kw_inline, tok::kw_mutable, tok::kw_register, tok::kw_typedef,
          tok::kw_friend, tok::kw_consteval);
      if (P.TryConsumeDeclarationSpecifier() == Parser::TPResult::Error)
        return false;
      SawType |= !Specifier;
    }
    return true;
  }

  /// Adds the names a simple declaration from the current token declares.
  void declareSimple() {
    declaredBy([&] {
      if (consumeSpecifiers())
        P.TryParseInitDeclaratorList(/*MayHaveTrailingReturnType=*/false);
    });
  }

  /// Adds the parameters of a lambda, from after its '('.
  void declareParameters() {
    declaredBy([&] {
      while (P.Tok.isNot(tok::r_paren) && !atEnd() && consumeSpecifiers()) {
        P.TryParseDeclarator(/*mayBeAbstract=*/true);
        P.SkipUntil(tok::comma, tok::r_paren,
                    Parser::StopAtSemi | Parser::StopBeforeMatch);
        if (!P.TryConsumeToken(tok::comma))
          break;
      }
    });
  }

  void popFrame() {
    Declared.resize(Frames.back().Names);
    Frames.pop_back();
  }

  /// The statement a header controls has ended: an 'else' continues it.
  void endControlled() {
    while (!Frames.empty() && (Frames.back().Phase == Frame::BodyBlock ||
                               Frames.back().Phase == Frame::BodyStatement)) {
      if (Frames.back().IsIf && P.Tok.is(tok::kw_else)) {
        Frames.back().IsIf = false;
        Frames.back().Phase = Frame::AwaitBody;
        return;
      }
      popFrame();
      // An enclosing statement that controlled this one as a statement ends
      // with it.
      if (Frames.empty() || Frames.back().Phase != Frame::BodyStatement ||
          Frames.back().Braces != Braces)
        return;
    }
  }

  /// At the start of a statement: a label is skipped, a declaration adds its
  /// names.
  void scanStatementStart(const Token &T) {
    StmtStart = false;
    if (T.isOneOf(tok::kw_case, tok::kw_default)) {
      P.SkipUntil(tok::colon, Parser::StopAtSemi);
      StmtStart = true;
      Prev = tok::colon;
      return;
    }
    if (T.is(tok::identifier) && P.NextToken().is(tok::colon)) {
      P.ConsumeToken();
      P.ConsumeToken();
      StmtStart = true;
      Prev = tok::colon;
      return;
    }
    bool MacroCall =
        T.is(tok::identifier) && (T.getIdentifierInfo()->isTIPlainMacro() ||
                                  P.NextToken().is(tok::exclaim));
    if (!MacroCall && !T.isOneOf(tok::at, tok::kw_consteval) &&
        tentatively([&] {
          return P.isCXXDeclarationStatement(
              /*DisambiguatingWithExpression=*/true);
        }))
      declareSimple();
  }

  /// At 'for', 'if', 'while', 'switch' or 'catch' \p T: opens its frame and
  /// adds the names its header declares first.
  void scanHeader(const Token &T) {
    bool IsIf = T.is(tok::kw_if);
    Prev = T.getKind();
    P.ConsumeToken();
    if (IsIf && P.Tok.is(tok::exclaim))
      P.ConsumeToken();
    if (IsIf && P.Tok.isOneOf(tok::kw_constexpr, tok::kw_consteval))
      P.ConsumeToken();
    if (P.Tok.isNot(tok::l_paren)) {
      // if consteval { }: a block.
      Frames.push_back(
          {Frame::AwaitBody, Declared.size(), Braces, Parens, IsIf});
      return;
    }
    Frames.push_back({Frame::Header, Declared.size(), Braces, Parens, IsIf});
    P.ConsumeParen();
    ++Parens;
    Prev = tok::l_paren;
    if (T.is(tok::kw_for)) {
      if (tentatively([&] { return P.isForInitDeclaration(); }))
        declareSimple();
    } else if (T.is(tok::kw_catch)) {
      if (P.Tok.isNot(tok::ellipsis))
        declareSimple();
    } else {
      auto K = tentatively([&] {
        return P.isCXXConditionDeclarationOrInitStatement(
            /*CanBeInitStmt=*/T.isNot(tok::kw_while),
            /*CanBeForRangeDecl=*/false);
      });
      if (K == Parser::ConditionOrInitStatement::ConditionDecl ||
          K == Parser::ConditionOrInitStatement::InitStmtDecl)
        declareSimple();
    }
  }

  /// Whether \p T is the '[' of a nested lambda, whose parameters belong to
  /// its body. ('[' after an operand, or after a keyword such as a type's, is
  /// a subscript or a declarator.)
  bool opensLambda(const Token &T) const {
    if (T.isNot(tok::l_square) || P.NextToken().is(tok::l_square))
      return false;
    bool AfterKeyword = tok::getKeywordSpelling(Prev) &&
                        !(Prev == tok::kw_return || Prev == tok::kw_co_return ||
                          Prev == tok::kw_co_yield || Prev == tok::kw_co_await ||
                          Prev == tok::kw_throw || Prev == tok::kw_else ||
                          Prev == tok::kw_do || Prev == tok::kw_case);
    return !AfterKeyword &&
           !(Prev == tok::identifier || Prev == tok::r_paren ||
             Prev == tok::r_square || Prev == tok::r_brace ||
             Prev == tok::numeric_constant || tok::isStringLiteral(Prev) ||
             tok::isAnnotation(Prev));
  }

  /// Scans what \p T, the current token, does; true if that consumed it.
  bool scanToken(const Token &T) {
    switch (T.getKind()) {
    case tok::identifier:
      return scanIdentifier(T);
    case tok::kw_this:
      CaptureThis(T.getLocation());
      return false;
    case tok::kw_else:
    case tok::kw_do:
      StmtStart = true;
      return false;
    case tok::l_square:
      ++Squares;
      return false;
    case tok::r_square:
      --Squares;
      if (!Frames.empty() && Frames.back().IsLambda &&
          Frames.back().Phase == Frame::Header &&
          Frames.back().Parens == Squares)
        Frames.back().Phase = Frame::AwaitBody;
      return false;
    case tok::l_paren:
      return scanOpenParen();
    case tok::r_paren:
      return scanCloseParen();
    case tok::semi:
      return scanSemi();
    case tok::l_brace:
      ++Braces;
      if (!Frames.empty() && Frames.back().Phase == Frame::AwaitBody)
        Frames.back().Phase = Frame::BodyBlock;
      else
        Frames.push_back({Frame::Block, Declared.size(), Braces, Parens});
      StmtStart = true;
      return false;
    case tok::r_brace:
      scanCloseBrace();
      return true;
    default:
      return false;
    }
  }

  /// A name; a macro call's arguments are tokens, scanned as they are.
  bool scanIdentifier(const Token &T) {
    if (!followsAccessOrScope(Prev))
      capture(T);
    if (P.NextToken().isNot(tok::exclaim))
      return false;
    P.ConsumeToken();
    P.ConsumeToken();
    Prev = tok::exclaim;
    if (P.Tok.isNot(tok::l_paren))
      return true;
    P.ConsumeParen();
    for (unsigned Depth = 1; Depth && !atEnd();) {
      const Token A = P.Tok;
      if (isOpenBracket(A))
        ++Depth;
      else if (isCloseBracket(A))
        --Depth;
      if (A.is(tok::identifier) && !followsAccessOrScope(Prev))
        capture(A);
      else if (A.is(tok::kw_this))
        CaptureThis(A.getLocation());
      consume();
    }
    return true;
  }

  /// A '(': after a lambda's introducer, its parameters.
  bool scanOpenParen() {
    ++Parens;
    if (Frames.empty() || !Frames.back().IsLambda ||
        Frames.back().Phase != Frame::AwaitBody)
      return false;
    Prev = tok::l_paren;
    P.ConsumeParen();
    declareParameters();
    return true;
  }

  /// A ')': the end of a header, then its body.
  bool scanCloseParen() {
    --Parens;
    if (Frames.empty() || Frames.back().IsLambda ||
        Frames.back().Phase != Frame::Header || Frames.back().Parens != Parens)
      return false;
    Frames.back().Phase = Frame::AwaitBody;
    Prev = tok::r_paren;
    P.ConsumeParen();
    if (P.Tok.isNot(tok::l_brace)) {
      Frames.back().Phase = Frame::BodyStatement;
      StmtStart = true;
    }
    return true;
  }

  /// A ';': in the header of an if or switch, the init-statement ends and the
  /// condition follows; else a statement ends.
  bool scanSemi() {
    if (!Frames.empty() && Frames.back().Phase == Frame::Header &&
        Parens == Frames.back().Parens + 1 && !Frames.back().IsLambda) {
      Prev = tok::semi;
      P.ConsumeToken();
      auto K = tentatively([&] {
        return P.isCXXConditionDeclarationOrInitStatement(
            /*CanBeInitStmt=*/false, /*CanBeForRangeDecl=*/false);
      });
      if (K == Parser::ConditionOrInitStatement::ConditionDecl)
        declareSimple();
      return true;
    }
    if (Frames.empty() || Frames.back().Phase != Frame::Header)
      StmtStart = true;
    if (Frames.empty() || Frames.back().Phase != Frame::BodyStatement ||
        Frames.back().Braces != Braces || Frames.back().Parens != Parens)
      return false;
    Prev = tok::semi;
    P.ConsumeToken();
    endControlled();
    return true;
  }

  /// A '}': a block ends; a lambda's body ends the lambda, an expression; a
  /// statement's block ends the statement.
  void scanCloseBrace() {
    Prev = tok::r_brace;
    P.ConsumeBrace();
    --Braces;
    StmtStart = true;
    if (Frames.empty())
      return;
    if (Frames.back().Phase == Frame::Block &&
        Frames.back().Braces == Braces + 1) {
      popFrame();
    } else if (Frames.back().Phase == Frame::BodyBlock &&
               Frames.back().Braces == Braces) {
      if (Frames.back().IsLambda) {
        popFrame();
        StmtStart = false;
      } else {
        Frames.back().Phase = Frame::BodyStatement;
        endControlled();
      }
    }
  }

  Parser &P;
  ArrayRef<Token> Toks;
  llvm::function_ref<void(const Token &, bool Local)> Name;
  llvm::function_ref<void(SourceLocation)> CaptureThis;
  /// The names the body declares, innermost last.
  SmallVector<const IdentifierInfo *, 16> Declared;
  SmallVector<Frame, 8> Frames;
  unsigned Braces = 0, Parens = 0, Squares = 0;
  bool StmtStart = false;
  tok::TokenKind Prev = tok::unknown;
  bool Suspended = false;
  /// What the eof that ends the copy is marked with.
  char Marker;
};

void TokenInjectionParser::scanKeptBody(
    ArrayRef<Token> Toks,
    llvm::function_ref<void(const Token &, bool Local)> Name,
    llvm::function_ref<void(SourceLocation)> CaptureThis) {
  KeptBodyScanner(P, Toks, Name, CaptureThis).run();
}

StmtResult TokenInjectionParser::parseLambdaBody() {
  sema::LambdaScopeInfo *LSI = P.Actions.getCurLambda();
  if (!P.getLangOpts().ExperimentalMacroSupport || !LSI ||
      !LSI->CallOperator->getDescribedFunctionTemplate())
    return P.ParseCompoundStatementBody();
  bool Default = LSI->ImpCaptureStyle != sema::LambdaScopeInfo::ImpCap_None;
  SemaTokenInjection &TI = P.Actions.TokenInjection();
  CachedTokens Toks;
  StoredBody How = storeTemplateBody(Toks, P.getCurScope());
  if (How == StoredBody::Kept && Default)
    captureNamedInKeptBody(Toks);
  if (How == StoredBody::Kept)
    return TI.BuildKeptTemplateBody(
        TI.captureWaitingSite(P.getCurScope(), LSI->CallOperator,
                              P.TemplateParameterDepth,
                              Toks.front().getLocation()),
        Toks);
  StmtResult Body = P.ParseCompoundStatementBody();
  if (How != StoredBody::AsIf)
    return Body;
  std::unique_ptr<AsIfBody> E = endAsIfBody();
  if (!E)
    return Body;
  removeReadDecls(LSI->CallOperator);
  E->Site.Context = LSI->CallOperator;
  if (Default)
    captureNamedInKeptBody(E->Toks);
  return TI.BuildKeptTemplateBody(E->Site, E->Toks);
}

//===----------------------------------------------------------------------===//
// Parsing injected tokens
//===----------------------------------------------------------------------===//

/// The state of a nested parse of injected tokens. The constructor detaches
/// the parser from what it is parsing (the outer parse); enterSite and
/// enterScope build the Scope chain of the injection site on the translation
/// unit scope; enterTokens makes the tokens, followed by sentinels, the only
/// input; the destructor removes the scopes and restores the outer parse.
class TokenInjectionParser::InjectedParseScope {
public:
  /// \p InPlace: the parse continues where the outer parse is
  /// (InjectionContext::InPlace): its scope, classes being parsed and
  /// template depth stay.
  InjectedParseScope(TokenInjectionParser &TIP, unsigned TemplateDepth,
                     SourceLocation Loc, bool InPlace = false);
  ~InjectedParseScope();

  /// Enters one scope per context from the translation unit down to
  /// \p Innermost, with the template-parameter frames of \p Site after the
  /// enclosing namespaces and, if \p LocalFrames, the other frames last.
  /// \p Innermost gets a function scope if it is a function.
  void enterSite(DeclContext *Innermost, const InjectionSite &Site,
                 bool LocalFrames);

  /// Enters a scope with the names of \p F (if any) bound in it.
  void enterScope(unsigned Flags, DeclContext *Entity,
                  const InjectionSite::Frame *F);

  /// Makes \p Toks the parser's input, followed by sentinels; \p Runs: the
  /// parse cache in them (prepareInjectedTokens()).
  void enterTokens(ArrayRef<Token> Toks, ArrayRef<ParsedRun> Runs = {});

  /// The parser has reached the end of the injected tokens (or, for
  /// is_well_formed, cut off parsing at its cut-off token: an eof without
  /// data).
  bool atEnd() const {
    return P.Tok.is(tok::eof) &&
           (P.Tok.getEofData() == this ||
            (TIP.CutOffParse == this && !P.Tok.getEofData()));
  }

  /// A '}' that matches nothing in the tokens tries to close what they are
  /// injected into (it must not end anything of the outer parse): diagnoses
  /// it by that context and skips the rest of the tokens.
  /// Returns true if there was one.
  ///
  /// The rule for stuck items (finishItem) is adapted (not copied) from
  /// brevzin/llvm-project, branch compiler-explorer/barry, commit
  /// 954c3daea842, clang/lib/Parse/ParseDeclCXX.cpp,
  /// Parser::ParseTokensAsClassMembers.
  bool skipStrayCloseBrace();

  /// Called after each item of a parse loop. Adds Sema's instantiation notes
  /// to parser errors (the parser reports to the diagnostics engine directly)
  /// and, if the item is stuck, diagnoses and consumes a token. An item is
  /// stuck if it \p Produced nothing and the current token is still \p First
  /// (a location alone does not tell: a sequence that was appended to itself
  /// repeats tokens with the same locations).
  void finishItem(const Token &First, unsigned ErrorsBefore, bool Produced);

  /// Parses items with \p ParseItem (which returns whether it produced
  /// anything) until the end of the tokens. A '}' that matches nothing ends
  /// the parse (skipStrayCloseBrace) before an item (the grammar of the item
  /// would end at it).
  template <typename ParseItemFn> void parseItems(ParseItemFn ParseItem) {
    while (!atEnd()) {
      if (skipStrayCloseBrace())
        break;
      // A well-formedness trial ends between two items: what follows the
      // tokens starts a new one.
      if (TIP.CutOffParse == this && P.Tok.is(tok::code_completion)) {
        TIP.CutOffAtBoundary = true;
        P.cutOffParsing();
        break;
      }
      Token First = P.Tok;
      unsigned ErrorsBefore = getNumErrors();
      finishItem(First, ErrorsBefore, ParseItem());
    }
  }

  /// Ends a position that parses one unit: diagnoses (with \p TrailingDiagID)
  /// and skips the tokens after it, and adds Sema's instantiation notes after
  /// errors. Returns whether the parse succeeded.
  bool finishUnit(unsigned TrailingDiagID);

  /// Parses '( expression-list )' (or '( )' if \p AllowEmptyParens) as a
  /// ParenListExpr, or a braced-init-list; the current token is '(' or '{'.
  ExprResult parseParenOrBraceInit(bool AllowEmptyParens);

  /// Consumes the rest of the tokens (after an error that has been
  /// diagnosed).
  void skipRest() {
    while (!atEnd())
      P.ConsumeAnyToken();
  }

  /// Marks the parse as failed although no error was reported.
  void setFailed() { Failed = true; }

  unsigned getNumErrors() const { return P.Diags.getNumErrors(); }
  bool succeeded() const {
    return !Failed && getNumErrors() == ErrorsAtStart &&
           !(Trap && Trap->hasErrorOccurred());
  }

  /// The ParsingClass of \p RD if an outer parse (the one this parse
  /// interrupted, or one that an enclosing nested parse interrupted) is
  /// parsing its definition. \p Innermost is set to the innermost class
  /// whose definition the outer parses are parsing.
  Parser::ParsingClass *findOuterClass(const CXXRecordDecl *RD,
                                       CXXRecordDecl *&Innermost) const;

  /// \p S was entered to rebuild the site, it is not being parsed.
  bool isSiteScope(const Scope *S) const { return SiteScopes.contains(S); }
  /// The current scope of the outer parse.
  Scope *getSavedScope() const { return SavedScope; }
  /// The nested parse this one is nested in, if any.
  InjectedParseScope *getEnclosing() const { return Enclosing; }

private:
  TokenInjectionParser &TIP;
  Parser &P;
  InjectedParseScope *Enclosing;
  SourceLocation Loc;
  bool InPlace;
  unsigned ErrorsAtStart;
  bool Failed = false;
  /// The site is at an instantiation (SemaTokenInjection::
  /// beginParseAtInstantiation).
  bool AtInstantiation = false;
  llvm::SmallPtrSet<const Scope *, 8> SiteScopes;

  Scope *SavedScope;
  Token SavedTok;
  unsigned short SavedParenCount, SavedBracketCount, SavedBraceCount;
  unsigned SavedTemplateParameterDepth;
  bool SavedGreaterThanIsOperator, SavedColonIsSacred, SavedInMessageExpression,
      SavedParsingGenericAssociationType, SavedDelayTemplateIdDestruction,
      SavedCalledSignatureHelp;
  OffsetOfKind SavedOffsetOfState;
  SourceLocation SavedPrevTokLocation, SavedExprStatementTokLoc;
  PreferredTypeBuilder SavedPreferredType;
  std::stack<Parser::ParsingClass *> SavedClassStack;
  SmallVector<TemplateIdAnnotation *, 16> SavedTemplateIds;
  SmallVector<const IdentifierInfo *, 8> SavedTentativelyDeclaredIdentifiers;
  Parser::AngleBracketTracker SavedAngleBrackets;

  std::optional<Preprocessor::IsolatedTokenStreamRAII> Isolation;
  /// In a SFINAE context, Sema traps its errors instead of reporting them, so
  /// the error count does not see them: the parse has a trap of its own,
  /// which shares the outer trap's deduction information and passes an error
  /// on to the outer trap when the parse ends.
  Sema::SFINAETrap *OuterTrap = nullptr;
  std::optional<Sema::SFINAETrap> Trap;
  /// The names bound in each scope entered, innermost last.
  SmallVector<SmallVector<NamedDecl *, 4>, 8> BoundPerScope;
};

TokenInjectionParser::InjectedParseScope::InjectedParseScope(
    TokenInjectionParser &TIP, unsigned TemplateDepth, SourceLocation Loc,
    bool InPlace)
    : TIP(TIP), P(TIP.P), Enclosing(TIP.InnermostParse), Loc(Loc),
      InPlace(InPlace), ErrorsAtStart(P.Diags.getNumErrors()),
      SavedScope(P.Actions.CurScope), SavedTok(P.Tok),
      SavedParenCount(P.ParenCount), SavedBracketCount(P.BracketCount),
      SavedBraceCount(P.BraceCount),
      SavedTemplateParameterDepth(P.TemplateParameterDepth),
      SavedGreaterThanIsOperator(P.GreaterThanIsOperator),
      SavedColonIsSacred(P.ColonIsSacred),
      SavedInMessageExpression(P.InMessageExpression),
      SavedParsingGenericAssociationType(P.ParsingGenericAssociationType),
      SavedDelayTemplateIdDestruction(P.DelayTemplateIdDestruction),
      SavedCalledSignatureHelp(P.CalledSignatureHelp),
      SavedOffsetOfState(P.OffsetOfState),
      SavedPrevTokLocation(P.PrevTokLocation),
      SavedExprStatementTokLoc(P.ExprStatementTokLoc),
      SavedPreferredType(P.PreferredType) {
  // Lookup must not see the locals of the outer parse: start from the
  // translation unit scope. In place, the tokens continue the outer parse.
  if (!InPlace) {
    P.Actions.CurScope = P.Actions.TUScope;
    P.TemplateParameterDepth = TemplateDepth;
    std::swap(SavedClassStack, P.ClassStack);
  }
  P.ParenCount = P.BracketCount = P.BraceCount = 0;
  P.GreaterThanIsOperator = true;
  P.ColonIsSacred = false;
  P.InMessageExpression = false;
  P.ParsingGenericAssociationType = false;
  P.DelayTemplateIdDestruction = false;
  P.CalledSignatureHelp = false;
  P.OffsetOfState = OffsetOfKind::Outside;
  std::swap(SavedTemplateIds, P.TemplateIds);
  std::swap(SavedTentativelyDeclaredIdentifiers,
            P.TentativelyDeclaredIdentifiers);
  std::swap(SavedAngleBrackets, P.AngleBrackets);
  TIP.InnermostParse = this;
  if ((OuterTrap = P.Actions.getSFINAEContext())) {
    if (sema::TemplateDeductionInfo *Info = OuterTrap->getDeductionInfo())
      Trap.emplace(P.Actions, *Info);
    else
      Trap.emplace(P.Actions, OuterTrap->withAccessChecking());
  }
}

TokenInjectionParser::InjectedParseScope::~InjectedParseScope() {
  if (AtInstantiation)
    P.Actions.TokenInjection().endParseAtInstantiation();
  if (Trap && Trap->hasErrorOccurred())
    OuterTrap->setErrorOccurred();
  Trap.reset();
  TIP.InnermostParse = Enclosing;
  // The bound names belong to the scopes they were declared in; remove them
  // before ActOnPopScope sees them.
  while (!BoundPerScope.empty()) {
    for (NamedDecl *D : BoundPerScope.back()) {
      P.getCurScope()->RemoveDecl(D);
      P.Actions.IdResolver.RemoveDecl(D);
    }
    BoundPerScope.pop_back();
    P.ExitScope();
  }
  P.DestroyTemplateIds();
  Isolation.reset();

  P.Actions.CurScope = SavedScope;
  P.Tok = SavedTok;
  P.ParenCount = SavedParenCount;
  P.BracketCount = SavedBracketCount;
  P.BraceCount = SavedBraceCount;
  P.TemplateParameterDepth = SavedTemplateParameterDepth;
  P.GreaterThanIsOperator = SavedGreaterThanIsOperator;
  P.ColonIsSacred = SavedColonIsSacred;
  P.InMessageExpression = SavedInMessageExpression;
  P.ParsingGenericAssociationType = SavedParsingGenericAssociationType;
  P.DelayTemplateIdDestruction = SavedDelayTemplateIdDestruction;
  P.CalledSignatureHelp = SavedCalledSignatureHelp;
  P.OffsetOfState = SavedOffsetOfState;
  P.PrevTokLocation = SavedPrevTokLocation;
  P.ExprStatementTokLoc = SavedExprStatementTokLoc;
  P.PreferredType = SavedPreferredType;
  if (!InPlace)
    std::swap(SavedClassStack, P.ClassStack);
  std::swap(SavedTemplateIds, P.TemplateIds);
  std::swap(SavedTentativelyDeclaredIdentifiers,
            P.TentativelyDeclaredIdentifiers);
  std::swap(SavedAngleBrackets, P.AngleBrackets);
}

void TokenInjectionParser::InjectedParseScope::enterScope(
    unsigned Flags, DeclContext *Entity, const InjectionSite::Frame *F) {
  P.EnterScope(Flags);
  SiteScopes.insert(P.getCurScope());
  if (Entity)
    P.getCurScope()->setEntity(Entity);
  BoundPerScope.emplace_back();
  if (!F)
    return;
  for (NamedDecl *D : F->Decls) {
    P.getCurScope()->AddDecl(D);
    P.Actions.IdResolver.AddDecl(D);
    BoundPerScope.back().push_back(D);
  }
}

void TokenInjectionParser::InjectedParseScope::enterSite(
    DeclContext *Innermost, const InjectionSite &Site, bool LocalFrames) {
  if (Site.AtInstantiation && !AtInstantiation) {
    AtInstantiation = true;
    P.Actions.TokenInjection().beginParseAtInstantiation();
  }
  bool TemplateFramesDone = false;
  auto EnterTemplateFrames = [&] {
    if (TemplateFramesDone)
      return;
    TemplateFramesDone = true;
    // A frame of template parameters bound to their arguments at
    // instantiation names no template parameter: an ordinary
    // scope, so that the tokens are parsed as non-dependent code.
    for (const InjectionSite::Frame &F : Site.Frames)
      if (F.IsTemplateParams)
        enterScope(llvm::any_of(F.Decls,
                                [](const NamedDecl *D) {
                                  return D->isTemplateParameter();
                                })
                       ? Scope::TemplateParamScope | Scope::DeclScope
                       : Scope::DeclScope,
                   nullptr, &F);
  };

  SmallVector<DeclContext *, 4> Chain;
  for (DeclContext *DC = Innermost; DC && !DC->isTranslationUnit();
       DC = DC->getLexicalParent())
    Chain.push_back(DC);
  for (DeclContext *DC : llvm::reverse(Chain)) {
    if (!DC->isFileContext())
      EnterTemplateFrames();
    unsigned Flags = Scope::DeclScope;
    if (isa<RecordDecl>(DC))
      Flags |= Scope::ClassScope;
    else if (isa<EnumDecl>(DC))
      Flags |= Scope::EnumScope;
    else if (DC == Innermost && DC->isFunctionOrMethod())
      Flags |= Scope::FnScope | Scope::CompoundStmtScope;
    enterScope(Flags, DC, nullptr);
  }
  EnterTemplateFrames();

  if (LocalFrames)
    for (const InjectionSite::Frame &F : Site.Frames)
      if (!F.IsTemplateParams)
        enterScope(Scope::DeclScope | Scope::CompoundStmtScope | F.Flags,
                   nullptr, &F);
}

/// The bound token \p T with a fresh expression for its constant at its
/// location, built as for a non-type template argument (a literal for an
/// integral or floating value, a ConstantExpr for a reflection): the sequence
/// holds one ConstantExpr per token, without a location and shared by every
/// injection of it, and a bare ConstantExpr over an OpaqueValueExpr is not
/// what Sema expects where it looks through full-expressions (a case label:
/// ActOnFinishSwitchStmt).
static Token freshBoundToken(Sema &S, const Token &T) {
  const ConstantExpr *CE = TokenSequence::getBoundValue(T);
  Token R = T;
  // In template code read with the arguments known, a reflection of an entity
  // of the template (a local class as read) is '^^' of it, replaced
  // by its instantiation with the rest of the code.
  if (S.TokenInjection().isParsingTemplateCode() &&
      CE->getAPValueResult().isReflection()) {
    ReflectionValue RV = CE->getAPValueResult().getReflection();
    SourceLocation Loc = T.getLocation();
    Expr *Of = nullptr;
    if (RV.isType() && RV.castAsType()->isDependentType())
      Of = CXXReflectExpr::Create(
          S.Context, Loc, S.Context.getTrivialTypeSourceInfo(RV.castAsType(), Loc));
    else if (const Decl *D = RV.isDeclaration() ? RV.getDecl() : nullptr;
             D && D->getDeclContext()->isDependentContext())
      Of = CXXReflectExpr::Create(S.Context, Loc, SourceRange(Loc), RV);
    if (Of) {
      R.setAnnotationValue(Of);
      return R;
    }
  }
  TemplateArgument Arg(S.Context, CE->getType(), CE->getAPValueResult());
  ExprResult E =
      S.BuildExpressionFromNonTypeTemplateArgument(Arg, T.getLocation());
  R.setAnnotationValue(E.getAsOpaquePointer());
  return R;
}

/// A punctuator or keyword token of kind \p K, spelled in the scratch buffer
/// and expanded at \p Loc (the entity token it is made for). Each made token
/// needs a location of its own: the parser finds the tokens an annotation
/// replaces in its token cache by their locations
/// (Preprocessor::AnnotateCachedTokens).
static Token makeToken(Preprocessor &PP, tok::TokenKind K,
                       SourceLocation Loc) {
  Token T;
  T.startToken();
  T.setKind(K);
  const char *Keyword = tok::getKeywordSpelling(K);
  PP.CreateString(Keyword ? Keyword : tok::getPunctuatorSpelling(K), T, Loc,
                  Loc);
  if (Keyword)
    T.setIdentifierInfo(PP.getIdentifierInfo(Keyword));
  return T;
}

/// Whether the tokens from \p I, a '<', are a balanced < ... > followed by
/// '::'.
static bool templateArgsThenScope(ArrayRef<Token> Toks, size_t I) {
  int Angle = 0, Other = 0;
  for (; I < Toks.size(); ++I) {
    switch (Toks[I].getKind()) {
    case tok::l_paren:
    case tok::l_square:
    case tok::l_brace:
    case tok::l_splice:
      ++Other;
      break;
    case tok::r_paren:
    case tok::r_square:
    case tok::r_brace:
    case tok::r_splice:
      if (--Other < 0)
        return false;
      break;
    case tok::less:
      if (!Other)
        ++Angle;
      break;
    case tok::greater:
    case tok::greatergreater:
      if (!Other) {
        Angle -= Toks[I].is(tok::greatergreater) ? 2 : 1;
        if (Angle <= 0)
          return Angle == 0 && I + 1 < Toks.size() &&
                 Toks[I + 1].is(tok::coloncolon);
      }
      break;
    default:
      break;
    }
  }
  return false;
}

namespace {
/// How an entity token is written where it is (materializeBoundTokens).
struct EntityTokenForm {
  /// As a type name ('typename [: r :]'); a 'typename' written before it is
  /// the implied one and is dropped.
  bool AsTypeName = false;
  /// Otherwise '[: r :]', after this keyword ('template', 'typename') if it
  /// is not tok::unknown.
  tok::TokenKind Keyword = tok::unknown;
};
} // namespace

/// The form of the entity token In[I] (materializeBoundTokens).
static EntityTokenForm getEntityTokenForm(ArrayRef<Token> In, size_t I) {
  EntityTokenForm Form;
  ReflectionValue R =
      TokenSequence::getBoundValue(In[I])->getAPValueResult().getReflection();
  tok::TokenKind Prev = I ? In[I - 1].getKind() : tok::eof;
  tok::TokenKind Next = I + 1 < In.size() ? In[I + 1].getKind() : tok::eof;
  TemplateDecl *TD =
      R.isTemplate() ? R.castAsTemplate().getAsTemplateDecl() : nullptr;
  if (R.isType() && Next != tok::coloncolon) {
    Form.AsTypeName = true;
    return Form;
  }
  if (Prev == tok::kw_typename)
    ; // The tokens say typename already.
  else if (isa_and_present<FunctionTemplateDecl>(TD))
    Form.Keyword = tok::kw_template;
  else if (TD && Next == tok::less)
    Form.Keyword = !templateArgsThenScope(In, I + 1) &&
                           isa<ClassTemplateDecl, TypeAliasTemplateDecl,
                               TemplateTemplateParmDecl>(TD)
                       ? tok::kw_typename
                       : tok::kw_template;
  return Form;
}

void TokenInjectionParser::shapeEntityTokens(ArrayRef<Token> In,
                                             SmallVectorImpl<Token> &Out) {
  for (size_t I = 0, N = In.size(); I != N; ++I) {
    const Token &Tok = In[I];
    if (!TokenSequence::isEntityToken(Tok) || Tok.isSpliceOperand()) {
      Out.push_back(Tok);
      continue;
    }
    EntityTokenForm Form = getEntityTokenForm(In, I);
    if (Form.AsTypeName) {
      if (I && In[I - 1].is(tok::kw_typename))
        Out.pop_back();
      Out.push_back(Tok);
      continue;
    }
    SourceLocation Loc = Tok.getLocation();
    if (Form.Keyword != tok::unknown)
      Out.push_back(makeToken(P.PP, Form.Keyword, Loc));
    Out.push_back(makeToken(P.PP, tok::l_splice, Loc));
    Out.push_back(Tok);
    Out.push_back(makeToken(P.PP, tok::r_splice, Loc));
    // Printed as written: '[: r :]' (-fdump-lang-class-final).
    Out.back().setFlag(Token::LeadingSpace);
  }
}

/// Writes \p In to \p Out as the parser reads it.
///
/// A value token is a fresh expression for its constant (freshBoundToken);
/// An entity token, the interpolation \(r) of a reflection, is exactly the
/// splice [: r :] written where it is, with 'typename' or 'template' implied
/// by what r is, and nothing else depends on the context: '[: \(r) :]' is
/// '[: [: r :] :]', '^^\(r)' is '^^[: r :]', the class being defined is not
/// its injected-class-name (a constructor is declared by name,
/// '\(id(identifier_of(cls)))('), a class-key written before a type is not
/// dropped. It is written as:
///  - for a type not followed by '::': a type name (annot_typename, i.e.
///    'typename [: r :]'); a 'typename' written before it is the implied one
///    and is dropped;
///  - otherwise '[: r :]', after 'template' for a function template, and for
///    a template followed by '<': after 'template' if the template arguments
///    are followed by '::', after 'typename' for a class or alias template or
///    a template template parameter, after 'template' otherwise (unless the
///    tokens say 'typename' already).
/// The reflection put between '[:' and ':]' is marked Token::SpliceOperand: it
/// is the operand of a splice, not an entity token, so when the same tokens
/// are materialized again (an entity token put into a nested literal by
/// '\^(r)' is injected with the outer tokens and again with the inner
/// literal's) the splice stays '[: r :]'.
static void materializeBoundTokens(Sema &S, Preprocessor &PP,
                                   ArrayRef<Token> In,
                                   SmallVectorImpl<Token> &Out) {
  Out.reserve(In.size());
  for (size_t I = 0, N = In.size(); I != N; ++I) {
    const Token &Tok = In[I];
    if (TokenSequence::isValueToken(Tok)) {
      Out.push_back(freshBoundToken(S, Tok));
      continue;
    }
    if (!TokenSequence::isEntityToken(Tok)) {
      Out.push_back(Tok);
      continue;
    }
    if (Tok.isSpliceOperand()) {
      Out.push_back(freshBoundToken(S, Tok));
      continue;
    }

    Token Entity = freshBoundToken(S, Tok);
    SourceLocation Loc = Tok.getLocation();
    EntityTokenForm Form = getEntityTokenForm(In, I);

    if (Form.AsTypeName) {
      // typename [: r :], built as the parser builds it: a
      // ReflectionSpliceType with the splice's source information, so that a
      // type that is not a type name (a pointer, a reference, an array) is
      // one type specifier like any other.
      if (I && In[I - 1].is(tok::kw_typename))
        Out.pop_back();
      TypeResult Type = TypeError();
      if (SpliceSpecifier *Splice = S.Reflection().BuildSpliceSpecifier(
              Loc, static_cast<Expr *>(Entity.getAnnotationValue()), Loc,
              /*TemplateArgs=*/nullptr))
        Type = S.Reflection().ActOnReflectionSpliceType(
            /*TypenameKWLoc=*/SourceLocation(), Splice);
      Token TypeTok;
      TypeTok.startToken();
      TypeTok.setKind(tok::annot_typename);
      TypeTok.setLocation(Loc);
      TypeTok.setAnnotationEndLoc(Loc);
      TypeTok.setAnnotationValue(
          Type.isUsable() ? Type.get().getAsOpaquePtr() : nullptr);
      Out.push_back(TypeTok);
      continue;
    }

    if (Form.Keyword != tok::unknown)
      Out.push_back(makeToken(PP, Form.Keyword, Loc));
    Out.push_back(makeToken(PP, tok::l_splice, Loc));
    Entity.setFlag(Token::SpliceOperand);
    Out.push_back(Entity);
    Out.push_back(makeToken(PP, tok::r_splice, Loc));
  }
}

void TokenInjectionParser::prepareInjectedTokens(
    SmallVectorImpl<Token> &Toks, ArrayRef<ParsedRun> Runs) {
  // The log keeps the tokens: a receiver taken from the expansion is tokens.
  logInjectedTokens(Toks);
  if (!Runs.empty()) {
    SmallVector<Token, 32> Marked;
    unsigned I = 0;
    for (const ParsedRun &R : Runs) {
      Marked.append(Toks.begin() + I, Toks.begin() + R.Begin);
      auto *PO = new (P.Actions.Context) ParsedOperand;
      // The pieces live as long as the call; the token, in a token cache,
      // may outlive it.
      PO->Tokens = ArrayRef<Token>(R.Piece->Tokens).copy(P.Actions.Context);
      if (R.First) {
        PO->E = R.Piece->E;
        PO->Context = P.Actions.CurContext;
        PO->Unevaluated = P.Actions.isUnevaluatedContext();
      }
      Token M;
      M.startToken();
      M.setKind(tok::annot_ti_parsed_operand);
      M.setLocation(Toks[R.Begin].getLocation());
      M.setAnnotationEndLoc(Toks[R.End - 1].getLocation());
      M.setAnnotationValue(PO);
      M.setFlagValue(Token::LeadingSpace,
                     Toks[R.Begin].hasLeadingSpace());
      Marked.push_back(M);
      I = R.End;
    }
    Marked.append(Toks.begin() + I, Toks.end());
    Toks.assign(Marked.begin(), Marked.end());
  }
  SmallVector<Token, 32> Mat;
  materializeBoundTokens(P.Actions, P.PP, Toks, Mat);
  // A keyword that names a macro, in the tokens (as the lexer
  // decides it for a file).
  for (size_t I = 0, N = Mat.size(); I + 2 < N; ++I)
    if (const IdentifierInfo *II =
            Mat[I].isAnnotation() ? nullptr : Mat[I].getIdentifierInfo();
        II && Mat[I].isNot(tok::identifier) && II->isTIKeywordMacroName() &&
        Mat[I + 1].is(tok::exclaim) &&
        Mat[I + 2].isOneOf(tok::l_paren, tok::l_square, tok::l_brace))
      Mat[I].setKind(tok::identifier);
  P.PP.dropInjectedModuleDeclarations(Mat);
  P.PP.runInjectedPragmas(Mat);
  Toks.assign(Mat.begin(), Mat.end());
}

void TokenInjectionParser::InjectedParseScope::enterTokens(
    ArrayRef<Token> Toks, ArrayRef<ParsedRun> Runs) {
  // Two sentinels, so that a parse that consumes one by mistake still stops
  // inside the injected stream.
  SmallVector<Token, 32> Mat(Toks.begin(), Toks.end());
  TIP.prepareInjectedTokens(Mat, Runs);
  // is_well_formed: the tokens end with a cut-off token, code completion's:
  // the parser stops where it is when it reaches it (cutOffParsing), and
  // what the tokens after it could still change is not diagnosed. It has no
  // data (the preprocessor would take it for an identifier); the eof
  // cutOffParsing() makes of it ends this parse (atEnd).
  bool CutOff = std::exchange(TIP.PendingCutOff, false);
  unsigned N = Mat.size();
  auto Buf = std::make_unique<Token[]>(N + 2 + CutOff);
  std::copy(Mat.begin(), Mat.end(), Buf.get());
  // At the end of the last token given (the one logged, which
  // collectLayerTokens() knows), not of its materialization.
  SourceLocation EndLoc = Toks.empty() ? Loc : Toks.back().getEndLoc();
  if (CutOff) {
    Buf[N] = Token::create(tok::code_completion, EndLoc);
    TIP.CutOffParse = this;
    ++N;
  }
  Buf[N] = Token::createEof(EndLoc, this);
  Buf[N + 1] = Buf[N];

  Isolation.emplace(P.PP);
  P.PP.EnterTokenStream(std::move(Buf), N + 2, /*DisableMacroExpansion=*/true,
                        /*IsReinject=*/true);
  P.PrevTokLocation = Loc;
  P.PP.Lex(P.Tok);
}

bool TokenInjectionParser::InjectedParseScope::skipStrayCloseBrace() {
  if (P.Tok.isNot(tok::r_brace))
    return false;
  // What the tokens are injected into: a class, a function, a namespace
  // other than the global one.
  enum { Class, Function, Namespace, None } What = None;
  const DeclContext *DC = P.Actions.CurContext;
  if (isa<RecordDecl>(DC))
    What = Class;
  else if (DC->isFunctionOrMethod())
    What = Function;
  else if (!DC->getRedeclContext()->isTranslationUnit())
    What = Namespace;
  if (What == None)
    P.Diag(P.Tok, diag::err_ti_injection_unexpected_close_brace);
  else
    P.Diag(P.Tok, diag::err_ti_injection_closes_definition) << What;
  P.Actions.PrintContextStack();
  skipRest();
  return true;
}

void TokenInjectionParser::InjectedParseScope::finishItem(const Token &First,
                                                          unsigned ErrorsBefore,
                                                          bool Produced) {
  if (!Produced && !atEnd() && P.Tok.getLocation() == First.getLocation() &&
      P.Tok.getKind() == First.getKind()) {
    if (getNumErrors() == ErrorsBefore)
      P.Diag(P.Tok, diag::err_ti_unexpected_injected_token);
    P.ConsumeAnyToken();
  }
  if (getNumErrors() != ErrorsBefore)
    P.Actions.PrintContextStack();
}

bool TokenInjectionParser::InjectedParseScope::finishUnit(
    unsigned TrailingDiagID) {
  if (!atEnd()) {
    // (Failed also when the diagnostic is suppressed: macro arguments.)
    P.Diag(P.Tok, TrailingDiagID);
    setFailed();
    skipRest();
  }
  if (succeeded())
    return true;
  P.Actions.PrintContextStack();
  return false;
}

ExprResult TokenInjectionParser::InjectedParseScope::parseParenOrBraceInit(
    bool AllowEmptyParens) {
  if (P.Tok.is(tok::l_brace))
    return P.ParseBraceInitializer();
  BalancedDelimiterTracker T(P, tok::l_paren);
  T.consumeOpen();
  Parser::ExprVector Exprs;
  bool Empty = AllowEmptyParens && P.Tok.is(tok::r_paren);
  // As Parser::ParseMemInitializer: after an error in the list, the rest of
  // the parentheses goes with it.
  if (!Empty && P.ParseExpressionList(Exprs)) {
    T.skipToEnd();
    return ExprError();
  }
  if (T.consumeClose())
    return ExprError();
  return P.Actions.ActOnParenListExpr(T.getOpenLocation(), T.getCloseLocation(),
                                      Exprs);
}

Parser::ParsingClass *TokenInjectionParser::InjectedParseScope::findOuterClass(
    const CXXRecordDecl *RD, CXXRecordDecl *&Innermost) const {
  Innermost = nullptr;
  for (const InjectedParseScope *I = this; I; I = I->Enclosing) {
    for (std::stack<Parser::ParsingClass *> Classes = I->SavedClassStack;
         !Classes.empty(); Classes.pop()) {
      Decl *D = Classes.top()->TagOrTemplate;
      if (auto *CTD = dyn_cast_or_null<ClassTemplateDecl>(D))
        D = CTD->getTemplatedDecl();
      if (!Innermost)
        Innermost = cast_or_null<CXXRecordDecl>(D);
      if (D == RD)
        return Classes.top();
    }
  }
  return nullptr;
}

/// The late-parsed parts of the members injected into a class template
/// specialization (sema::LatePartsMode::AtCompletion), and the site of the
/// injection, at which they are parsed after the completion.
class TokenInjectionParser::InjectedLateParts final : public sema::LateParts {
public:
  InjectedLateParts(Parser &P, CXXRecordDecl *Class, const InjectionSite &Site)
      : P(P), Site(Site),
        PC(new Parser::ParsingClass(Class, /*TopLevelClass=*/true,
                                    /*IsInterface=*/false)) {}
  ~InjectedLateParts() override { P.DeallocateParsedClasses(PC); }

  Parser &P;
  InjectionSite Site;
  Parser::ParsingClass *PC;
};

/// The expression evaluation context of a function body.
static Sema::ExpressionEvaluationContext
getBodyEvaluationContext(const DeclContext *DC) {
  if (const auto *FD = dyn_cast<FunctionDecl>(DC))
    if (FD->isImmediateFunction())
      return Sema::ExpressionEvaluationContext::ImmediateFunctionContext;
  return Sema::ExpressionEvaluationContext::PotentiallyEvaluated;
}

bool TokenInjectionParser::ParseInjected(InjectedPosition Pos,
                                         ArrayRef<Token> Toks,
                                         const InjectionContext &Ctx,
                                         InjectedResult &Result) {
  llvm::TimeTraceScope Trace("ParseInjected", [&] {
    return std::to_string(Toks.size()) + " tokens";
  });
  // -fconsteval-profile: the parse time of what an evaluation injected.
  ConstevalProfiler::InjectedParseScope Profile(P.getActions().getASTContext());
  // Decided before the parse saves the outer one.
  bool ReachConsumerWithEnclosing =
      reachesConsumerWithEnclosing(Pos, Ctx.Owner);
  assert((!Ctx.InPlace || Pos == InjectedPosition::DeclarationSeq ||
          Pos == InjectedPosition::MemberSpecification ||
          Pos == InjectedPosition::StatementSeq ||
          Pos == InjectedPosition::Expression) ==
             (Pos != InjectedPosition::Decorators) &&
         "only sequences and trial expressions are parsed in place; "
         "decorators always are");
  // Injected tokens never declare the entity of a decorated declaration
  // being parsed around them (a hook of on_substitution that runs while its
  // declarator is parsed, say); decorators parsed for it are its own.
  std::optional<HideDecorators> Hidden;
  if (Pos != InjectedPosition::Decorators)
    Hidden.emplace(*this);
  InjectedParseScope IPS(*this, Ctx.TemplateDepth, Ctx.Loc, Ctx.InPlace);
  switch (Pos) {
  case InjectedPosition::StatementSeq:
    parseStatementSeq(IPS, Toks, Ctx, Result);
    break;
  case InjectedPosition::MemberSpecification:
    parseMemberSpecification(IPS, Toks, Ctx, Result);
    break;
  case InjectedPosition::DeclarationSeq:
    parseInjectedDeclarations(IPS, Toks, Ctx, ReachConsumerWithEnclosing);
    break;
  case InjectedPosition::Expression:
    parseExpression(IPS, Toks, Ctx, Result);
    break;
  case InjectedPosition::FunctionBody:
    parseFunctionBody(IPS, Toks, Ctx, ReachConsumerWithEnclosing);
    break;
  case InjectedPosition::Initializer:
    parseInitializer(IPS, Toks, Ctx, ReachConsumerWithEnclosing);
    break;
  case InjectedPosition::MemInitializer:
    parseMemInitializer(IPS, Toks, Ctx, Result);
    break;
  case InjectedPosition::ExpressionList:
    parseExpressionList(IPS, Toks, Ctx, Result);
    break;
  case InjectedPosition::Decorators:
    parseDecorators(IPS, Toks, Ctx, Result);
    break;
  case InjectedPosition::ClassHead:
    parseClassHead(IPS, Toks, Ctx, Result);
    break;
  case InjectedPosition::TypeId:
    parseTypeId(IPS, Toks, Ctx, Result);
    break;
  case InjectedPosition::Enumerators:
    parseEnumerators(IPS, Toks, Ctx, Result);
    break;
  case InjectedPosition::StatementVariable:
    parseStatementVariable(IPS, Toks, Ctx, Result);
    break;
  case InjectedPosition::Parameters:
    parseParameters(IPS, Toks, Ctx, Result);
    break;
  }
  return IPS.succeeded();
}

void TokenInjectionParser::parseInjectedDeclarations(
    InjectedParseScope &IPS, ArrayRef<Token> Toks, const InjectionContext &Ctx,
    bool ReachConsumerWithEnclosing) {
  // Into a namespace from elsewhere (queue_injection(^^ns, ...),
  // define_outside): its block in this module unit.
  InjectionContext Into = Ctx;
  if (auto *NS = dyn_cast<NamespaceDecl>(Ctx.Context); NS && !Ctx.InPlace) {
    Into.Context = reopenInCurrentModule(P.Actions, NS, Ctx.Loc);
    Into.Owner = cast<Decl>(Into.Context);
  }
  // Tokens put into a namespace from elsewhere are declarations at this
  // point of the translation unit, whatever template code is being read:
  // what was declared before is seen (a second definition is a
  // redefinition), not only the names of the template's definition.
  std::optional<SemaTokenInjection::LookupMarkScope> NoMark;
  if (!Ctx.InPlace)
    NoMark.emplace(P.Actions.TokenInjection(), /*Mark=*/0);
  parseDeclarationSeq(IPS, Toks, Into, ReachConsumerWithEnclosing);
}

bool TokenInjectionParser::reachesConsumerWithEnclosing(
    InjectedPosition Pos, const Decl *Owner) const {
  // The declarations of a namespace and the definitions of functions and
  // variables declared in one (the consumer walks the declarations of a
  // namespace, but not the member functions of a class).
  const DeclContext *DC = nullptr;
  switch (Pos) {
  case InjectedPosition::DeclarationSeq:
    DC = Decl::castToDeclContext(Owner);
    break;
  case InjectedPosition::FunctionBody:
  case InjectedPosition::Initializer:
    DC = Owner->getLexicalDeclContext();
    break;
  case InjectedPosition::StatementSeq:
  case InjectedPosition::MemberSpecification:
  case InjectedPosition::Expression:
  case InjectedPosition::MemInitializer:
  case InjectedPosition::ExpressionList:
  case InjectedPosition::Decorators:
  case InjectedPosition::ClassHead:
  case InjectedPosition::TypeId:
  case InjectedPosition::Enumerators:
  case InjectedPosition::StatementVariable:
  case InjectedPosition::Parameters:
    return false;
  }
  return DC->getRedeclContext()->isFileContext() && isBeingParsed(DC);
}

void TokenInjectionParser::parseStatementSeq(InjectedParseScope &IPS,
                                             ArrayRef<Token> Toks,
                                             const InjectionContext &Ctx,
                                             InjectedResult &Result) {
  assert(Ctx.Context && Ctx.Context->isFunctionOrMethod() &&
         "statements are injected into a function");
  EnterExpressionEvaluationContext EvalContext(
      P.Actions, getBodyEvaluationContext(Ctx.Context));
  if (!Ctx.InPlace) {
    IPS.enterSite(Ctx.Context, Ctx, /*LocalFrames=*/true);
    // The block of the injected statements.
    IPS.enterScope(Scope::DeclScope | Scope::CompoundStmtScope, nullptr,
                   nullptr);
  }
  IPS.enterTokens(Toks);
  IPS.parseItems([&] {
    // The statement list: a consteval block among the statements appends
    // itself and what it injects (onStatementEnd).
    Parser::StmtVector Stmts;
    StmtResult R = P.ParseStatementOrDeclaration(
        Stmts, Parser::ParsedStmtContext::Compound);
    if (R.isUsable())
      Stmts.push_back(R.get());
    if (Stmts.empty())
      return false;
    if (Ctx.OnStatement)
      Ctx.OnStatement(Stmts);
    else
      Result.Stmts.append(Stmts.begin(), Stmts.end());
    return true;
  });
}

void TokenInjectionParser::parseMemberSpecification(
    InjectedParseScope &IPS, ArrayRef<Token> Toks, const InjectionContext &Ctx,
    InjectedResult &Result) {
  CXXRecordDecl *Class = cast<CXXRecordDecl>(Ctx.Owner);
  // Without an OpenClass, members are added to the complete class
  // (SemaOpenEntity::addMembersToCompleteClass).
  bool Complete = !Ctx.OpenClass;
  assert((Complete ? Class == P.Actions.OpenEntity().getCompleteClassAddition()
                   : Class == Ctx.OpenClass->getClass()) &&
         "members are injected into an open class or added to a complete one");
  if (Ctx.InPlace) {
    // The member-specification of Class goes on: its scope, ParsingClass
    // (which collects the late-parsed parts) and Sema state are current.
    assert(!P.ClassStack.empty() && P.getCurrentClass().TagOrTemplate &&
           "in place, the class is being parsed");
    EnterExpressionEvaluationContext EvalContext(
        P.Actions, Sema::ExpressionEvaluationContext::PotentiallyEvaluated);
    IPS.enterTokens(Toks);
    parseInjectedMembers(IPS, Class, Ctx.Access, Complete, Result);
    return;
  }
  if (Complete)
    injectIntoCompleteClass(IPS, Toks, Ctx, Result);
  else
    injectIntoOpenClass(IPS, Toks, Ctx, Result);
}

/// The consumer walks a class's static data members and nested classes when
/// it sees the class. It has seen a complete class already, so what is added
/// to it is handed over here: a static data member, which may be a definition
/// (an inline one), and a nested class, with those of its own. A class
/// instantiated from a template is not walked: the consumer sees the static
/// data members of the template through their instantiation, an added one
/// only here.
void TokenInjectionParser::handOverAddedMembers(const CXXRecordDecl *Class,
                                                bool Complete, DeclGroupRef G) {
  bool Instantiated =
      Class->getTemplateSpecializationKind() == TSK_ImplicitInstantiation;
  if (!Complete && !Instantiated)
    return;
  for (Decl *D : G) {
    auto *VD = dyn_cast<VarDecl>(D);
    if ((VD && VD->isStaticDataMember()) || (Complete && isa<CXXRecordDecl>(D)))
      P.Actions.getASTConsumer().HandleTopLevelDecl(DeclGroupRef(D));
  }
}

void TokenInjectionParser::parseInjectedMembers(InjectedParseScope &IPS,
                                                CXXRecordDecl *Class,
                                                AccessSpecifier AS,
                                                bool Complete,
                                                InjectedResult &Result) {
  DeclSpec::TST TagType = Class->isUnion()       ? DeclSpec::TST_union
                          : Class->isStruct()    ? DeclSpec::TST_struct
                          : Class->isInterface() ? DeclSpec::TST_interface
                                                 : DeclSpec::TST_class;
  IPS.parseItems([&] {
    if (P.Tok.is(tok::kw_namespace)) {
      skipInjectedNamespace();
      return true;
    }
    ParsedAttributes AccessAttrs(P.AttrFactory);
    Parser::DeclGroupPtrTy G = P.ParseCXXClassMemberDeclarationWithPragmas(
        AS, AccessAttrs, TagType, Class);
    if (G && !CheckingWellFormed)
      handOverAddedMembers(Class, Complete, G.get());
    // Before the next one, which may name what it declared.
    if (Complete)
      P.Actions.OpenEntity().checkCompleteClassAddition();
    return bool(G);
  });
  Result.Access = AS;
}

void TokenInjectionParser::skipInjectedNamespace() {
  // Not a member. The parser's recovery for it (a '}' of the class forgotten
  // before the namespace) does not apply: the class does not end in injected
  // tokens, and the '};' it pushes would come back before the namespace for
  // ever.
  P.Diag(P.Tok, diag::err_expected_unqualified_id) << /*C++*/ 1;
  P.ConsumeToken();
  P.SkipUntil(tok::l_brace, Parser::StopAtSemi | Parser::StopBeforeMatch);
  if (P.Tok.is(tok::l_brace)) {
    P.ConsumeBrace();
    P.SkipUntil(tok::r_brace);
  }
}

void TokenInjectionParser::parseLateDeclarationParts(Parser::ParsingClass &PC,
                                                     bool FinishMemberDecls) {
  P.ParseLexedPragmas(PC);
  P.ParseLexedAttributes(PC);
  P.ParseLexedMethodDeclarations(PC);
  if (FinishMemberDecls)
    P.Actions.ActOnFinishCXXMemberDecls();
  P.ParseLexedMemberInitializers(PC);
}

void TokenInjectionParser::injectIntoCompleteClass(InjectedParseScope &IPS,
                                                   ArrayRef<Token> Toks,
                                                   const InjectionContext &Ctx,
                                                   InjectedResult &Result) {
  // A member-specification of its own, as if the class were reopened, whose
  // late-parsed parts are parsed at once.
  CXXRecordDecl *Class = cast<CXXRecordDecl>(Ctx.Owner);
  Sema::ContextRAII SavedContext(P.Actions, Class);
  EnterExpressionEvaluationContext EvalContext(
      P.Actions, Sema::ExpressionEvaluationContext::PotentiallyEvaluated);
  IPS.enterSite(Class, Ctx, /*LocalFrames=*/false);
  auto *PC = new Parser::ParsingClass(Class, /*TopLevelClass=*/true,
                                      /*IsInterface=*/false);
  P.ClassStack.push(PC);
  Sema::ParsingClassState State = P.Actions.PushParsingClass();
  IPS.enterTokens(Toks);
  parseInjectedMembers(IPS, Class, Ctx.Access, /*Complete=*/true, Result);
  parseLateDeclarationParts(*PC, /*FinishMemberDecls=*/true);
  P.ParseLexedMethodDefs(*PC);
  P.Actions.PopParsingClass(State);
  P.ClassStack.pop();
  P.DeallocateParsedClasses(PC);
}

Parser::ParsingClass *
TokenInjectionParser::latePartsCollector(InjectedParseScope &IPS,
                                         const InjectionContext &Ctx) {
  sema::OpenClass &OC = *Ctx.OpenClass;
  CXXRecordDecl *Class = OC.getClass();
  switch (OC.getLatePartsMode()) {
  case sema::LatePartsMode::JoinOuter: {
    // The class's own, parsed at the end of the class. Not while the
    // definition of a class nested in it is being parsed.
    CXXRecordDecl *Innermost;
    Parser::ParsingClass *PC = IPS.findOuterClass(Class, Innermost);
    assert(PC && "the outer parse is parsing the class");
    if (Innermost != Class) {
      P.Diag(Ctx.Loc, diag::err_ti_inject_into_enclosing_class)
          << Class << Innermost;
      return nullptr;
    }
    return PC;
  }
  case sema::LatePartsMode::AtCompletion:
    // One per specialization, parsed after its completion
    // (finishInjectedClass).
    if (!OC.getLateParts())
      OC.setLateParts(std::make_unique<InjectedLateParts>(P, Class, Ctx));
    return static_cast<InjectedLateParts *>(OC.getLateParts())->PC;
  }
  llvm_unreachable("unknown late parts mode");
}

void TokenInjectionParser::injectIntoOpenClass(InjectedParseScope &IPS,
                                               ArrayRef<Token> Toks,
                                               const InjectionContext &Ctx,
                                               InjectedResult &Result) {
  Parser::ParsingClass *PC = latePartsCollector(IPS, Ctx);
  if (!PC)
    return;
  CXXRecordDecl *Class = Ctx.OpenClass->getClass();
  Sema::ContextRAII SavedContext(P.Actions, Class);
  EnterExpressionEvaluationContext EvalContext(
      P.Actions, Sema::ExpressionEvaluationContext::PotentiallyEvaluated);
  IPS.enterSite(Class, Ctx, /*LocalFrames=*/false);
  // As in a class body; the depth goes down again between injections, so
  // that a specialization instantiated later from outside any class
  // finishes as a non-nested class.
  P.ClassStack.push(PC);
  Sema::ParsingClassState State = P.Actions.PushParsingClass();
  size_t LateBefore = PC->LateParsedDeclarations.size();
  IPS.enterTokens(Toks);
  parseInjectedMembers(IPS, Class, Ctx.Access, /*Complete=*/false, Result);
  if (CheckingWellFormed && PC->LateParsedDeclarations.size() > LateBefore)
    parseTrialLateParts(*PC, LateBefore, Class);
  // Not Parser::PopParsingClass: the ParsingClass keeps the late-parsed
  // parts.
  P.Actions.PopParsingClass(State);
  P.ClassStack.pop();
}

void TokenInjectionParser::parseTrialLateParts(Parser::ParsingClass &PC,
                                               size_t LateBefore,
                                               CXXRecordDecl *Class) {
  // A trial in a class being defined parses the complete-class contexts of
  // the members it added now (the members are undone after it); what later
  // members could still make well-formed is not counted
  // (WellFormedDiagnostics).
  auto *Trial = new Parser::ParsingClass(Class,
                                         /*TopLevelClass=*/true,
                                         /*IsInterface=*/false);
  Trial->LateParsedDeclarations.append(PC.LateParsedDeclarations.begin() +
                                           LateBefore,
                                       PC.LateParsedDeclarations.end());
  PC.LateParsedDeclarations.truncate(LateBefore);
  llvm::SaveAndRestore<const CXXRecordDecl *> InLate(TrialLateClass, Class);
  P.ClassStack.push(Trial);
  parseLateDeclarationParts(*Trial, /*FinishMemberDecls=*/false);
  P.ParseLexedMethodDefs(*Trial);
  P.ClassStack.pop();
  P.DeallocateParsedClasses(Trial);
}

void TokenInjectionParser::finishInjectedClass(sema::OpenClass &OC) {
  assert(OC.getLatePartsMode() == sema::LatePartsMode::AtCompletion &&
         OC.getLateParts() && "late parts of an injected specialization");
  auto &L = static_cast<InjectedLateParts &>(*OC.getLateParts());
  CXXRecordDecl *Class = OC.getClass();
  // Names are looked up as where the members were injected.
  std::optional<SemaTokenInjection::LookupMarkScope> Mark;
  if (L.Site.LookupMark)
    Mark.emplace(P.Actions.TokenInjection(), L.Site.LookupMark);
  InjectedParseScope IPS(*this, L.Site.TemplateDepth, L.Site.Loc);
  Sema::ContextRAII SavedContext(P.Actions, Class);
  EnterExpressionEvaluationContext EvalContext(
      P.Actions, Sema::ExpressionEvaluationContext::PotentiallyEvaluated);
  IPS.enterSite(Class, L.Site, /*LocalFrames=*/false);
  // No tokens: the passes enter the cached tokens of each part, isolated
  // from a token cache of the outer parse.
  IPS.enterTokens({});
  P.ClassStack.push(L.PC);
  Sema::ParsingClassState State = P.Actions.PushParsingClass();
  parseLateDeclarationParts(*L.PC, /*FinishMemberDecls=*/true);
  {
    // The bodies of its member functions are read when they are used, as
    // those of a class template's members (keepInjectedBody).
    llvm::SaveAndRestore<const CXXRecordDecl *> Keep(KeepBodiesOf, Class);
    llvm::SaveAndRestore<const InjectionSite *> KeepSite(KeepBodiesSite,
                                                         &L.Site);
    P.ParseLexedMethodDefs(*L.PC);
  }
  P.Actions.PopParsingClass(State);
  P.ClassStack.pop();
}

bool TokenInjectionParser::keepInjectedBody(FunctionDecl *FD,
                                            CachedTokens &Toks) {
  // Members of a class template specialization (an instantiated local class
  // is read with its function). A member template's body is a template's; a
  // member of a nested class is read with its class.
  // One used already (by a member read before the bodies, the initializer of
  // a static block's variable) is read now.
  // With -fexperimental-macro-support: a member injected into a
  // member list read for a specialization (the copy, template code; its
  // tokens are deeper in injections than the class) keeps its body as
  // template code, read when the member is instantiated.
  auto *Class = dyn_cast<CXXRecordDecl>(FD->getDeclContext());
  if (P.getLangOpts().ExperimentalMacroSupport && Class &&
      Class->isDependentContext() &&
      P.Actions.TokenInjection().isReadingKeptClassCode() &&
      !FD->getDescribedFunctionTemplate() && !Toks.empty() &&
      nestingDepth(FD->getLocation()) > nestingDepth(Class->getLocation())) {
    keepTemplateBody(FD, Toks, P.getCurScope());
    FD->setWillHaveBody(false);
    return true;
  }
  if (!KeepBodiesOf || !isa<ClassTemplateSpecializationDecl>(KeepBodiesOf) ||
      FD->getDeclContext() != KeepBodiesOf || FD->isTemplated() ||
      Toks.empty() || FD->isUsed(/*CheckUsedAttr=*/false))
    return false;
  FD->setBody(
      P.Actions.TokenInjection().BuildKeptTemplateBody(*KeepBodiesSite, Toks));
  FD->setWillHaveBody(false);
  return true;
}

void TokenInjectionParser::ReadInjectedBody(FunctionDecl *FD,
                                            ArrayRef<Token> Toks,
                                            const InjectionSite &Site) {
  auto *Class = cast<CXXRecordDecl>(FD->getDeclContext());
  // A body read here is not kept again (a use while the injected members'
  // bodies are kept).
  llvm::SaveAndRestore<const CXXRecordDecl *> Keep(KeepBodiesOf, nullptr);
  InjectedParseScope IPS(*this, Site.TemplateDepth, Site.Loc);
  Sema::ContextRAII SavedContext(P.Actions, Class);
  EnterExpressionEvaluationContext EvalContext(
      P.Actions, Sema::ExpressionEvaluationContext::PotentiallyEvaluated);
  IPS.enterSite(Class, Site, /*LocalFrames=*/false);
  IPS.enterTokens({});
  auto *PC = new Parser::ParsingClass(Class, /*TopLevelClass=*/true,
                                      /*IsInterface=*/false);
  auto *LM = new Parser::LexedMethod(&P, FD);
  LM->Toks.append(Toks.begin(), Toks.end());
  PC->LateParsedDeclarations.push_back(LM);
  P.ClassStack.push(PC);
  Sema::ParsingClassState State = P.Actions.PushParsingClass();
  P.ParseLexedMethodDefs(*PC);
  P.Actions.PopParsingClass(State);
  P.ClassStack.pop();
  P.DeallocateParsedClasses(PC);
}

/// Attaches \p D, declared at an instantiation of a template of \p M, to M;
/// visible here, as an instantiated friend is.
static void attachToModule(Decl *D, Module *M) {
  D->setModuleOwnershipKind(Decl::ModuleOwnershipKind::Visible);
  D->setLocalOwningModule(M);
  if (auto *TD = dyn_cast<TemplateDecl>(D))
    if (Decl *Pattern = TD->getTemplatedDecl())
      attachToModule(Pattern, M);
  if (auto *NS = dyn_cast<NamespaceDecl>(D))
    for (Decl *Member : NS->decls())
      attachToModule(Member, M);
}

void TokenInjectionParser::parseDeclarationSeq(
    InjectedParseScope &IPS, ArrayRef<Token> Toks, const InjectionContext &Ctx,
    bool ReachConsumerWithEnclosing) {
  DeclContext *NS = Decl::castToDeclContext(Ctx.Owner);
  // NS may be a linkage specification or export block (in place, or the
  // block a decorated entity stands in: define_outside).
  assert(NS->getRedeclContext()->isFileContext() &&
         "declarations are injected into a namespace");
  // The parser hands each top-level declaration to the consumer when it ends.
  // If that has not happened yet for the one containing NS, the injected
  // declarations reach the consumer with it; otherwise (NS is the translation
  // unit, or was closed already) they go to the consumer one by one.
  std::optional<Sema::ContextRAII> SavedContext;
  if (!Ctx.InPlace) {
    SavedContext.emplace(P.Actions, NS);
    IPS.enterSite(NS, Ctx, /*LocalFrames=*/false);
  }
  EnterExpressionEvaluationContext EvalContext(
      P.Actions, Sema::ExpressionEvaluationContext::PotentiallyEvaluated);
  IPS.enterTokens(Toks);
  IPS.parseItems([&] {
    ParsedAttributes DeclAttrs(P.AttrFactory);
    ParsedAttributes DeclSpecAttrs(P.AttrFactory);
    while (P.MaybeParseCXX11Attributes(DeclAttrs) ||
           P.MaybeParseGNUAttributes(DeclSpecAttrs) ||
           P.MaybeParseMicrosoftAttributes(DeclSpecAttrs))
      ;
    Parser::DeclGroupPtrTy G =
        P.ParseExternalDeclaration(DeclAttrs, DeclSpecAttrs);
    if (G && Ctx.AttachTo)
      for (Decl *D : G.get())
        attachToModule(D, Ctx.AttachTo);
    if (G && !ReachConsumerWithEnclosing && !CheckingWellFormed)
      P.Actions.getASTConsumer().HandleTopLevelDecl(G.get());
    return bool(G);
  });
}

/// \p S is the scope of a namespace, linkage specification or export block
/// that is being parsed.
static bool isFileContextBlockScope(const Scope *S) {
  // Declarator and initializer scopes of out-of-line definitions (not
  // declaration scopes) and template parameter scopes have the semantic
  // context as entity.
  const DeclContext *E = S->getEntity();
  return E && (S->getFlags() & Scope::DeclScope) && !S->isTemplateParamScope() &&
         isa<NamespaceDecl, LinkageSpecDecl, ExportDecl>(E);
}

bool TokenInjectionParser::isBeingParsed(const DeclContext *NS) const {
  // The scopes being parsed: those of the current parse, except the ones a
  // nested parse entered for its site, and those of each outer parse.
  const Scope *S = P.getCurScope();
  for (const InjectedParseScope *I = InnermostParse;; I = I->getEnclosing()) {
    for (; S; S = S->getParent()) {
      if ((I && I->isSiteScope(S)) || !isFileContextBlockScope(S))
        continue;
      for (const DeclContext *DC = NS; DC && !DC->isTranslationUnit();
           DC = DC->getLexicalParent())
        if (DC == S->getEntity())
          return true;
    }
    if (!I)
      return false;
    S = I->getSavedScope();
  }
}

void TokenInjectionParser::parseStatementVariable(InjectedParseScope &IPS,
                                                  ArrayRef<Token> Toks,
                                                  const InjectionContext &Ctx,
                                                  InjectedResult &Result) {
  IPS.enterSite(Ctx.Context, Ctx, /*LocalFrames=*/true);
  // One declaration of that place, with no terminating ';': what follows it
  // is a syntax error there.
  SmallVector<Token, 16> All(Toks.begin(), Toks.end());
  size_t Begin;
  size_t DeclEnd =
      replacementDeclarationEnd(All, Begin, /*InStatement=*/true);
  if (DeclEnd < All.size()) {
    diagnoseAfterStatementDeclaration(All[DeclEnd], Ctx.StatementEnd);
    All.resize(DeclEnd);
  }
  // The declaration stands when only what followed it was wrong.
  unsigned ErrorsBefore = IPS.getNumErrors();
  // The token that ends the declaration there: ':' of a range-for, whose
  // range is parsed (ForRangeInit::RangeParsed), ';' otherwise.
  bool ForRange = Ctx.StatementEnd == tok::colon;
  Token End;
  End.startToken();
  End.setKind(ForRange ? tok::colon : tok::semi);
  End.setLocation(Toks.empty() ? Ctx.Loc : Toks.back().getEndLoc());
  End.setLength(0);
  All.push_back(End);
  IPS.enterTokens(All);
  Parser::ForRangeInit FRI;
  FRI.RangeParsed = true;
  ParsedAttributes Attrs(P.AttrFactory), DeclSpecAttrs(P.AttrFactory);
  SourceLocation ParsedEnd;
  Parser::DeclGroupPtrTy DG = P.ParseSimpleDeclaration(
      DeclaratorContext::ForInit, ParsedEnd, Attrs, DeclSpecAttrs,
      /*RequireSemi=*/false, ForRange ? &FRI : nullptr);
  if (!ForRange)
    P.TryConsumeToken(tok::semi);
  IPS.finishUnit(diag::err_ti_unexpected_injected_token);
  if (!DG || IPS.getNumErrors() != ErrorsBefore) {
    IPS.setFailed();
    return;
  }
  for (Decl *D : DG.get())
    Result.Decls.push_back(D);
}

void TokenInjectionParser::parseExpression(InjectedParseScope &IPS,
                                           ArrayRef<Token> Toks,
                                           const InjectionContext &Ctx,
                                           InjectedResult &Result) {
  // In place, the tokens continue the outer parse (a well-formedness trial
  // of a (consteval { })).
  if (!Ctx.InPlace)
    IPS.enterSite(Ctx.Context, Ctx, /*LocalFrames=*/true);
  // Template code read at an instantiation (a kept part): its packs first.
  SmallVector<Token, 64> Expanded(Toks.begin(), Toks.end());
  expandPackPatterns(Expanded);
  IPS.enterTokens(Expanded);
  ExprResult E = Ctx.OperatorMacro ? parseOperatorResult(IPS, Ctx.OperatorMacro,
                                                         Ctx.OperatorLoc)
                                   : P.ParseExpression();
  if (!IPS.finishUnit(diag::err_ti_tokens_after_injected_expression))
    E = ExprError();
  if (E.isInvalid())
    IPS.setFailed();
  Result.Expr = E;
}

void TokenInjectionParser::parseDecorators(InjectedParseScope &IPS,
                                           ArrayRef<Token> Toks,
                                           const InjectionContext &Ctx,
                                           InjectedResult &Result) {
  // Decorators (macros among them stay unexpanded:
  // the caller expands them) and attribute-specifiers, in any order.
  IPS.enterTokens(Toks);
  ParsedAttributes Attrs(P.AttrFactory);
  // The position of the token at \p Loc in Toks (the end if none).
  auto IndexOf = [&](SourceLocation Loc) {
    for (size_t I = 0, N = Toks.size(); I != N; ++I)
      if (Toks[I].getLocation() == Loc)
        return I;
    return Toks.size();
  };
  while (!IPS.atEnd()) {
    if (P.Tok.is(tok::at)) {
      if (!parseDecorator(Result.Exprs))
        IPS.setFailed();
      continue;
    }
    SourceLocation Begin = P.Tok.getLocation();
    if (P.MaybeParseAttributes(Parser::PAKM_CXX11 | Parser::PAKM_GNU |
                                   Parser::PAKM_Declspec,
                               Attrs)) {
      if (Ctx.DeferAttributes) {
        size_t B = IndexOf(Begin);
        size_t E = IPS.atEnd() ? Toks.size() : IndexOf(P.Tok.getLocation());
        if (B < E)
          Result.Attributes.append(Toks.begin() + B, Toks.begin() + E);
      }
      continue;
    }
    P.Diag(P.Tok, diag::err_ti_decorator_macro_expansion);
    IPS.skipRest();
  }
  // The attributes apply to the entity as if they were written on its
  // declaration.
  if (!Attrs.empty() && Ctx.Owner && !Ctx.DeferAttributes)
    P.Actions.ProcessDeclAttributeList(P.getCurScope(), Ctx.Owner, Attrs);
  IPS.finishUnit(diag::err_ti_decorator_macro_expansion);
}

void TokenInjectionParser::parseClassHead(InjectedParseScope &IPS,
                                          ArrayRef<Token> Toks,
                                          const InjectionContext &Ctx,
                                          InjectedResult &Result) {
  auto *Class = cast<CXXRecordDecl>(Ctx.Owner);
  Sema::ContextRAII SavedContext(P.Actions, Ctx.Context);
  IPS.enterSite(Ctx.Context, Ctx, /*LocalFrames=*/false);
  EnterExpressionEvaluationContext EvalContext(
      P.Actions, Sema::ExpressionEvaluationContext::PotentiallyEvaluated);
  IPS.enterTokens(Toks);
  ParsedAttributes Attrs(P.AttrFactory);
  while (!IPS.atEnd()) {
    if (P.Tok.is(tok::at)) {
      if (!parseDecorator(Result.Exprs))
        IPS.setFailed();
      continue;
    }
    if (P.MaybeParseAttributes(Parser::PAKM_CXX11 | Parser::PAKM_GNU |
                                   Parser::PAKM_Declspec,
                               Attrs))
      continue;
    if (P.Tok.is(tok::colon))
      P.ParseBaseClause(Class);
    break;
  }
  if (!Attrs.empty())
    P.Actions.ProcessDeclAttributeList(P.getCurScope(), Class, Attrs);
  IPS.finishUnit(diag::err_ti_unexpected_injected_token);
}

void TokenInjectionParser::parseEnumerators(InjectedParseScope &IPS,
                                            ArrayRef<Token> Toks,
                                            const InjectionContext &Ctx,
                                            InjectedResult &Result) {
  // As TemplateDeclInstantiator::InstantiateEnumDefinition declares the
  // enumerators of a specialization, after those it has declared so far.
  auto *Enum = cast<EnumDecl>(Ctx.Owner);
  Sema::ContextRAII SavedContext(P.Actions, Enum);
  IPS.enterSite(Enum, Ctx, /*LocalFrames=*/false);
  IPS.enterTokens(Toks);
  EnumConstantDecl *Last = nullptr;
  for (Decl *M : Enum->decls())
    if (auto *EC = dyn_cast<EnumConstantDecl>(M))
      Last = EC;
  while (!IPS.atEnd()) {
    if (P.Tok.isNot(tok::identifier)) {
      P.Diag(P.Tok, diag::err_expected) << tok::identifier;
      IPS.setFailed();
      IPS.skipRest();
      break;
    }
    IdentifierInfo *Id = P.Tok.getIdentifierInfo();
    SourceLocation IdLoc = P.ConsumeToken();
    ParsedAttributes Attrs(P.AttrFactory);
    P.MaybeParseAttributes(Parser::PAKM_CXX11 | Parser::PAKM_GNU, Attrs);
    ExprResult Value;
    if (P.TryConsumeToken(tok::equal)) {
      EnterExpressionEvaluationContext ConstantEvaluated(
          P.Actions, Sema::ExpressionEvaluationContext::ConstantEvaluated);
      Value = P.ParseConstantExpressionInExprEvalContext();
      if (Value.isInvalid()) {
        IPS.setFailed();
        IPS.skipRest();
        break;
      }
    }
    EnumConstantDecl *EC =
        P.Actions.CheckEnumConstant(Enum, Last, IdLoc, Id, Value.get());
    if (!EC) {
      IPS.setFailed();
      IPS.skipRest();
      break;
    }
    if (!Attrs.empty())
      P.Actions.ProcessDeclAttributeList(P.getCurScope(), EC, Attrs);
    EC->setAccess(Enum->getAccess());
    Enum->addDecl(EC);
    Result.Decls.push_back(EC);
    Last = EC;
    if (!P.TryConsumeToken(tok::comma))
      break;
  }
  IPS.finishUnit(diag::err_ti_unexpected_injected_token);
}

void TokenInjectionParser::parseTypeId(InjectedParseScope &IPS,
                                       ArrayRef<Token> Toks,
                                       const InjectionContext &Ctx,
                                       InjectedResult &Result) {
  Sema::ContextRAII SavedContext(P.Actions, Ctx.Context);
  IPS.enterSite(Ctx.Context, Ctx, /*LocalFrames=*/false);
  IPS.enterTokens(Toks);
  TypeResult T = P.ParseTypeName();
  if (!IPS.finishUnit(diag::err_ti_unexpected_injected_token) ||
      T.isInvalid()) {
    IPS.setFailed();
    return;
  }
  TypeSourceInfo *TSI = nullptr;
  QualType Ty = Sema::GetTypeFromParser(T.get(), &TSI);
  if (Ty.isNull()) {
    IPS.setFailed();
    return;
  }
  Result.Type =
      TSI ? TSI : P.Actions.Context.getTrivialTypeSourceInfo(Ty, Toks[0].getLocation());
}

void TokenInjectionParser::parseParameters(InjectedParseScope &IPS,
                                           ArrayRef<Token> Toks,
                                           const InjectionContext &Ctx,
                                           InjectedResult &Result) {
  // As the parameter-declaration-clause of a member function declared in
  // the class: its decorators run on the parameters once they are the
  // function's (SemaDecorator::rewriteInstantiatedParameters).
  Sema::ContextRAII SavedContext(P.Actions, Ctx.Context);
  IPS.enterSite(Ctx.Context, Ctx, /*LocalFrames=*/false);
  IPS.enterScope(Scope::FunctionPrototypeScope | Scope::DeclScope |
                     Scope::FunctionDeclarationScope,
                 nullptr, nullptr);
  IPS.enterTokens(Toks);
  DeclSpec DS(P.AttrFactory);
  Declarator Function(DS, ParsedAttributesView::none(),
                      DeclaratorContext::Member);
  P.Actions.ActOnStartFunctionDeclarationDeclarator(Function,
                                                    P.TemplateParameterDepth);
  ParsedAttributes FirstArgAttrs(P.AttrFactory);
  SmallVector<DeclaratorChunk::ParamInfo, 8> ParamInfo;
  SourceLocation EllipsisLoc;
  if (!IPS.atEnd())
    P.ParseParameterDeclarationClause(
        DeclaratorContext::Prototype, FirstArgAttrs, ParamInfo, EllipsisLoc,
        /*IsACXXFunctionDeclaration=*/false, /*OuterLateParamAttrs=*/nullptr,
        /*DeferDefaultArgs=*/false, &Function);
  P.Actions.ActOnFinishFunctionDeclarationDeclarator(Function);
  if (EllipsisLoc.isValid())
    P.Diag(EllipsisLoc, diag::err_ti_unexpected_injected_token);
  if (!IPS.finishUnit(diag::err_ti_unexpected_injected_token) ||
      EllipsisLoc.isValid()) {
    IPS.setFailed();
    return;
  }
  for (const DeclaratorChunk::ParamInfo &PI : ParamInfo)
    Result.Decls.push_back(PI.Param);
}

void TokenInjectionParser::parseFunctionBody(InjectedParseScope &IPS,
                                             ArrayRef<Token> Toks,
                                             const InjectionContext &Ctx,
                                             bool ReachConsumerWithEnclosing) {
  // Modelled on Parser::ParseLexedMethodDef and ParseLateTemplatedFuncDef.
  auto *FD = cast<FunctionDecl>(Ctx.Owner);
  assert(!FD->isDefined() && "a function that is not defined");
  assert(!FD->getDescribedFunctionTemplate() &&
         "the body of a function template: when a feature asks");
  DeclContext *LexicalParent = FD->getLexicalParent();
  Sema::ContextRAII SavedContext(P.Actions, LexicalParent);
  IPS.enterSite(LexicalParent, Ctx, /*LocalFrames=*/false);
  IPS.enterTokens(Toks);
  if (P.Tok.isNot(tok::l_brace) && P.Tok.isNot(tok::colon) &&
      P.Tok.isNot(tok::kw_try)) {
    P.Diag(P.Tok, diag::err_expected_fn_body);
    IPS.skipRest();
    IPS.finishUnit(diag::err_ti_unexpected_injected_token);
    return;
  }

  {
    Parser::ParseScope FnScope(&P, Scope::FnScope | Scope::DeclScope |
                                       Scope::CompoundStmtScope);
    Sema::FPFeaturesStateRAII SaveFPFeatures(P.Actions);
    Decl *D = P.Actions.ActOnStartOfFunctionDef(P.getCurScope(), FD);
    P.ParseFunctionBody(D, FnScope);
  }
  IPS.finishUnit(diag::err_ti_unexpected_injected_token);
  if (!ReachConsumerWithEnclosing)
    P.Actions.getASTConsumer().HandleTopLevelDecl(DeclGroupRef(FD));
}

/// The binary operators a fold-expression may have ([expr.prim.fold]).
static bool isFoldOperator(tok::TokenKind K) {
  switch (K) {
  case tok::plus: case tok::minus: case tok::star: case tok::slash:
  case tok::percent: case tok::caret: case tok::amp: case tok::pipe:
  case tok::lessless: case tok::greatergreater: case tok::plusequal:
  case tok::minusequal: case tok::starequal: case tok::slashequal:
  case tok::percentequal: case tok::caretequal: case tok::ampequal:
  case tok::pipeequal: case tok::lesslessequal:
  case tok::greatergreaterequal: case tok::equal: case tok::equalequal:
  case tok::exclaimequal: case tok::less: case tok::greater:
  case tok::lessequal: case tok::greaterequal: case tok::ampamp:
  case tok::pipepipe: case tok::comma: case tok::periodstar:
  case tok::arrowstar:
    return true;
  default:
    return false;
  }
}

namespace {
/// A token of a pack expansion's input, with what it does to template
/// argument lists: a '<' that opens one, a '>' or '>>' that closes one or two.
struct PatternToken {
  Token T;
  bool Opens = false;
  unsigned char Closes = 0;
};

/// Expands the pack expansions in tokens read at an instantiation (where the
/// sizes of packs are known) whose patterns hold a macro call or a block: each
/// such pattern... becomes the copies of the pattern for the elements of its
/// packs, with each pack P in copy I written P...[I]; folds become the
/// operators between the copies.
class PackPatternExpander {
public:
  /// The uses of names in the tokens, each with whether the tokens declare
  /// the name where it is used.
  using UseMap = llvm::DenseMap<SourceLocation, bool>;

  /// \p ScanUses finds the uses of names in \p Toks; it is called when first
  /// needed. The tokens of the copies made, and those that end a copy, are
  /// added to \p CopyTokens and \p CopyEnds.
  PackPatternExpander(Parser &P, Preprocessor &PP, ArrayRef<Token> Toks,
                      ArrayRef<ParmVarDecl *> Params,
                      llvm::function_ref<UseMap()> ScanUses,
                      llvm::DenseSet<SourceLocation> &CopyTokens,
                      llvm::DenseSet<SourceLocation> &CopyEnds)
      : P(P), S(P.getActions()), PP(PP), Toks(Toks), Params(Params),
        ScanUses(ScanUses), CopyTokens(CopyTokens), CopyEnds(CopyEnds) {}

  /// The tokens with their pack expansions expanded.
  SmallVector<Token, 128> expand();

private:
  /// What a lookup of the name before a '<' found ([temp.names]/3).
  enum class Found { Nothing, Template, Functions, Other };

  ParmVarDecl *param(const IdentifierInfo *II) const;
  const UseMap &uses();
  bool isLocal(const Token &T);
  bool namesPack(const Token &T);
  void lookup(LookupResult &R, DeclContext *DC);
  static Found kindOf(LookupResult &R);
  DeclContext *scopeOf(NamedDecl *D);
  bool opensTemplateArguments(size_t I);
  bool namesTemplateInScope(size_t ColonColon, LookupResult &R);
  QualType objectType(size_t I);
  std::optional<bool> namesMemberTemplate(size_t I, LookupResult &R);
  const NamedDecl *packOf(const Token &T);

  SmallVector<PatternToken, 128> markTemplateArguments();
  bool expandable(ArrayRef<PatternToken> Pattern, unsigned &Size);
  void giveOwnLocation(Token &T, SourceLocation At);
  void copyPattern(ArrayRef<PatternToken> Pattern, unsigned I,
                   SmallVectorImpl<PatternToken> &Out, SourceLocation Site);
  void markCopyEnd(SourceLocation End, const PatternToken *After);
  bool expandRightFold(ArrayRef<PatternToken> In, size_t &I, size_t Start,
                       SmallVectorImpl<PatternToken> &Out);
  bool expandLeftFold(ArrayRef<PatternToken> In, size_t &I,
                      SmallVectorImpl<PatternToken> &Out);
  bool expandList(ArrayRef<PatternToken> In, size_t &I,
                  SmallVectorImpl<PatternToken> &Out);

  Parser &P;
  Sema &S;
  Preprocessor &PP;
  ArrayRef<Token> Toks;
  ArrayRef<ParmVarDecl *> Params;
  llvm::function_ref<UseMap()> ScanUses;
  std::optional<UseMap> Uses;
  llvm::DenseSet<SourceLocation> &CopyTokens;
  llvm::DenseSet<SourceLocation> &CopyEnds;
};
} // namespace

static PatternToken patternPunctuator(tok::TokenKind K, SourceLocation Loc) {
  return {punctuatorAt(K, Loc)};
}

/// Whether the name at \p Pattern[J] is a member or qualified name: no pack.
static bool isMemberOrQualified(ArrayRef<PatternToken> Pattern, size_t J) {
  return J &&
         Pattern[J - 1].T.isOneOf(tok::period, tok::arrow, tok::coloncolon);
}

/// Whether \p X is a binary operator a fold-expression may have.
static bool isFoldOperator(const PatternToken &X) {
  return !X.Opens && !X.Closes && isFoldOperator(X.T.getKind());
}

/// Where the pattern ending at \p Out's end starts: after the ',', the
/// opening bracket (or template argument list) or the ':' before it at its
/// level.
static size_t patternStart(ArrayRef<PatternToken> Out) {
  unsigned Depth = 0, Angles = 0;
  for (size_t J = Out.size(); J-- > 0;) {
    const PatternToken &X = Out[J];
    if (isCloseBracket(X.T)) {
      ++Depth;
    } else if (isOpenBracket(X.T)) {
      if (!Depth)
        return J + 1;
      --Depth;
    } else if (Depth) {
      continue;
    } else if (X.Closes) {
      Angles += X.Closes;
    } else if (X.Opens) {
      if (!Angles)
        return J + 1;
      --Angles;
    } else if (!Angles &&
               X.T.isOneOf(tok::comma, tok::colon, tok::semi, tok::equal)) {
      return J + 1;
    }
  }
  return 0;
}

/// The index of the ')' that closes the fold whose tokens after the '...'
/// start at \p In[From]; \p In's size if there is none.
static size_t foldClose(ArrayRef<PatternToken> In, size_t From) {
  unsigned Depth = 0;
  for (size_t J = From, N = In.size(); J != N; ++J) {
    if (isOpenBracket(In[J].T))
      ++Depth;
    else if (isCloseBracket(In[J].T) && Depth-- == 0)
      return J;
  }
  return In.size();
}

ParmVarDecl *PackPatternExpander::param(const IdentifierInfo *II) const {
  for (ParmVarDecl *PVD : Params)
    if (PVD->getIdentifier() == II)
      return PVD;
  return nullptr;
}

const PackPatternExpander::UseMap &PackPatternExpander::uses() {
  if (!Uses)
    Uses = ScanUses();
  return *Uses;
}

/// Whether \p T is a use of a name the tokens declare there.
bool PackPatternExpander::isLocal(const Token &T) {
  auto It = uses().find(T.getLocation());
  return It != uses().end() && It->second;
}

/// Whether a name spelled like a pack is that pack: a use of the name that
/// the tokens do not declare there (a lambda parameter, a local of the
/// pattern hides it; a declarator-id is no use).
bool PackPatternExpander::namesPack(const Token &T) {
  auto It = uses().find(T.getLocation());
  return It != uses().end() && !It->second;
}

void PackPatternExpander::lookup(LookupResult &R, DeclContext *DC) {
  R.suppressDiagnostics();
  if (DC)
    S.LookupQualifiedName(R, DC);
  else
    S.LookupName(R, P.getCurScope());
}

PackPatternExpander::Found PackPatternExpander::kindOf(LookupResult &R) {
  if (R.empty())
    return Found::Nothing;
  bool Functions = true;
  for (NamedDecl *D : R) {
    D = D->getUnderlyingDecl();
    if (isa<TemplateDecl>(D))
      return Found::Template;
    Functions &= isa<FunctionDecl>(D);
  }
  return Functions ? Found::Functions : Found::Other;
}

/// The class or namespace a nested-name-specifier naming \p D names, if it is
/// known.
DeclContext *PackPatternExpander::scopeOf(NamedDecl *D) {
  D = D->getUnderlyingDecl();
  if (auto *NS = dyn_cast<NamespaceDecl>(D))
    return NS;
  if (auto *NA = dyn_cast<NamespaceAliasDecl>(D))
    return NA->getNamespace();
  if (auto *TD = dyn_cast<TypeDecl>(D)) {
    QualType T = S.Context.getTypeDeclType(TD);
    if (T->isDependentType())
      return nullptr;
    if (auto *RD = T->getAsCXXRecordDecl())
      return RD->hasDefinition() ? RD->getDefinition() : nullptr;
    if (auto *ED = T->getAsEnumDecl())
      return ED;
  }
  return nullptr;
}

/// Whether the '<' at Toks[I] opens a template argument list, as the parser
/// decides it: after a name that names a template ([temp.names]/3), after
/// 'template', after a cast keyword. At an instantiation the names are known;
/// a name the tokens declare before is no template, and the type of an object
/// they declare is not known.
bool PackPatternExpander::opensTemplateArguments(size_t I) {
  if (!I)
    return false;
  const Token &Prev = Toks[I - 1];
  if (Prev.isOneOf(tok::kw_template, tok::kw_static_cast, tok::kw_dynamic_cast,
                   tok::kw_const_cast, tok::kw_reinterpret_cast))
    return true;
  if (Prev.isNot(tok::identifier))
    return false;
  const Token *Before = I >= 2 ? &Toks[I - 2] : nullptr;
  if (Before && Before->is(tok::kw_template))
    return true;
  const IdentifierInfo *II = Prev.getIdentifierInfo();
  LookupResult R(S, II, Prev.getLocation(), Sema::LookupOrdinaryName);
  if (Before && Before->is(tok::coloncolon))
    return namesTemplateInScope(I - 2, R);
  if (Before && Before->isOneOf(tok::period, tok::arrow) && I >= 3) {
    if (std::optional<bool> Member = namesMemberTemplate(I, R))
      return *Member;
  } else if (isLocal(Prev) || param(II)) {
    return false;
  }
  lookup(R, nullptr);
  Found K = kindOf(R);
  return K == Found::Template || K == Found::Functions || K == Found::Nothing;
}

/// For the name after the '::' at Toks[ColonColon], looked up in \p R:
/// whether it names a template in the class or namespace the
/// nested-name-specifier before it names.
bool PackPatternExpander::namesTemplateInScope(size_t ColonColon,
                                               LookupResult &R) {
  SmallVector<const Token *, 4> Path;
  size_t K = ColonColon;
  bool Global = false;
  while (true) {
    if (K >= 1 && Toks[K - 1].is(tok::identifier)) {
      Path.push_back(&Toks[K - 1]);
      if (K >= 2 && Toks[K - 2].is(tok::coloncolon)) {
        K -= 2;
        continue;
      }
      break;
    }
    if (K >= 1 &&
        Toks[K - 1].isOneOf(tok::greater, tok::r_paren, tok::greatergreater))
      return false; // a template-id or decltype: not known here
    Global = true;
    break;
  }
  DeclContext *DC = Global ? S.Context.getTranslationUnitDecl() : nullptr;
  for (size_t J = Path.size(); J-- > 0;) {
    const Token &C = *Path[J];
    if (!DC && isLocal(C))
      return false;
    LookupResult CR(S, C.getIdentifierInfo(), C.getLocation(),
                    Sema::LookupNestedNameSpecifierName);
    lookup(CR, DC);
    if (!CR.isSingleResult())
      return false;
    DC = scopeOf(CR.getFoundDecl());
    if (!DC)
      return false;
  }
  lookup(R, DC);
  return kindOf(R) == Found::Template;
}

/// The type of the object expression before the '.' or '->' at Toks[I - 2],
/// when it is 'this' or a name known here; null otherwise.
QualType PackPatternExpander::objectType(size_t I) {
  const Token &Object = Toks[I - 3];
  if (Object.is(tok::kw_this) && Toks[I - 2].is(tok::arrow))
    return S.getCurrentThisType();
  if (Object.isNot(tok::identifier) || isLocal(Object))
    return QualType();
  if (ParmVarDecl *PVD = param(Object.getIdentifierInfo()))
    return PVD->getType();
  LookupResult OR(S, Object.getIdentifierInfo(), Object.getLocation(),
                  Sema::LookupOrdinaryName);
  lookup(OR, nullptr);
  if (OR.isSingleResult())
    if (auto *VD = dyn_cast<ValueDecl>(OR.getFoundDecl()->getUnderlyingDecl()))
      return VD->getType();
  return QualType();
}

/// For the member name before the '<' at Toks[I], looked up in \p R: whether
/// it names a template in the class of the object expression; none if that
/// class does not decide it (the name is then looked up as unqualified).
std::optional<bool> PackPatternExpander::namesMemberTemplate(size_t I,
                                                             LookupResult &R) {
  QualType T = objectType(I);
  if (T.isNull())
    return std::nullopt;
  T = T.getNonReferenceType();
  if (Toks[I - 2].is(tok::arrow) && T->isPointerType())
    T = T->getPointeeType();
  if (auto *RD = T->getAsCXXRecordDecl(); RD && RD->hasDefinition()) {
    lookup(R, RD->getDefinition());
    if (Found K = kindOf(R); K != Found::Nothing)
      return K == Found::Template;
    if (T->isDependentType())
      return false;
    R.clear();
  } else if (T->isDependentType()) {
    return false;
  }
  return std::nullopt;
}

/// The pack an identifier names, if any.
const NamedDecl *PackPatternExpander::packOf(const Token &T) {
  if (T.isNot(tok::identifier))
    return nullptr;
  const IdentifierInfo *II = T.getIdentifierInfo();
  if (ParmVarDecl *PVD = param(II))
    return PVD->isParameterPack() ? PVD : nullptr;
  LookupResult R(S, II, T.getLocation(), Sema::LookupOrdinaryName);
  R.suppressDiagnostics();
  if (!S.LookupName(R, P.getCurScope()) || !R.isSingleResult())
    return nullptr;
  const NamedDecl *D = R.getFoundDecl();
  bool Pack = false;
  if (const auto *TTP = dyn_cast<TemplateTypeParmDecl>(D))
    Pack = TTP->isParameterPack();
  else if (const auto *NTTP = dyn_cast<NonTypeTemplateParmDecl>(D))
    Pack = NTTP->isParameterPack();
  else if (const auto *TTP = dyn_cast<TemplateTemplateParmDecl>(D))
    Pack = TTP->isParameterPack();
  else if (const auto *VD = dyn_cast<VarDecl>(D))
    Pack = VD->isParameterPack();
  return Pack ? D : nullptr;
}

/// The tokens, with the '<' that open a template argument list and the '>'
/// (or '>>') that close one or two marked.
SmallVector<PatternToken, 128> PackPatternExpander::markTemplateArguments() {
  SmallVector<PatternToken, 128> In;
  SmallVector<bool, 16> Stack; // true: a template argument list
  for (size_t I = 0, N = Toks.size(); I != N; ++I) {
    PatternToken X{Toks[I]};
    const Token &T = X.T;
    if (isOpenBracket(T)) {
      Stack.push_back(false);
    } else if (isCloseBracket(T)) {
      while (!Stack.empty() && Stack.back())
        Stack.pop_back();
      if (!Stack.empty())
        Stack.pop_back();
    } else if (T.is(tok::less) && opensTemplateArguments(I)) {
      X.Opens = true;
      Stack.push_back(true);
    } else if (T.isOneOf(tok::greater, tok::greatergreater) && !Stack.empty() &&
               Stack.back()) {
      Stack.pop_back();
      X.Closes = 1;
      if (T.is(tok::greatergreater) && !Stack.empty() && Stack.back()) {
        Stack.pop_back();
        X.Closes = 2;
      }
    }
    In.push_back(X);
  }
  return In;
}

/// Whether \p Pattern holds a macro call or a block and no pack expansion of
/// its own, and names packs of one size, which is put in \p Size.
bool PackPatternExpander::expandable(ArrayRef<PatternToken> Pattern,
                                     unsigned &Size) {
  bool Macro = false;
  UnsignedOrNone Found = std::nullopt;
  for (size_t J = 0, N = Pattern.size(); J != N; ++J) {
    const Token &T = Pattern[J].T;
    if (T.is(tok::ellipsis))
      return false;
    if ((T.is(tok::identifier) && J + 1 != N &&
         Pattern[J + 1].T.is(tok::exclaim)) ||
        (T.isOneOf(tok::kw_consteval, tok::kw_static) && J + 1 != N &&
         Pattern[J + 1].T.is(tok::l_brace)) ||
        (T.is(tok::identifier) && T.getIdentifierInfo()->isTIPlainMacro()))
      Macro = true;
    if (isMemberOrQualified(Pattern, J))
      continue;
    if (const NamedDecl *D = packOf(T); D && namesPack(T)) {
      UnsignedOrNone N = S.TokenInjection().packSizeAtInstantiation(D);
      if (!N || (Found && *Found != *N))
        return false;
      Found = N;
    }
  }
  if (!Macro || !Found)
    return false;
  Size = *Found;
  return true;
}

/// Gives \p T a location of its own, an expansion at \p At: a token is found
/// by its location (the receiver of a macro call, getReceiverTokens).
void PackPatternExpander::giveOwnLocation(Token &T, SourceLocation At) {
  T.setLocation(PP.createInsertedExpansionLoc(
      T.getLocation(), At, At, std::max(T.getLength(), 1u),
      /*TokenRange=*/true, SrcMgr::ExpansionKind::Injection));
}

/// Appends to \p Out the copy of \p Pattern for element \p I: each pack it
/// names is P...[I]. The '...[I]' after a pack are expansions at the pack
/// spelled there, and copies after the first are expansions at the
/// expansion's '...' (\p Site) spelled at the pattern.
void PackPatternExpander::copyPattern(ArrayRef<PatternToken> Pattern,
                                      unsigned I,
                                      SmallVectorImpl<PatternToken> &Out,
                                      SourceLocation Site) {
  size_t From = Out.size();
  for (size_t J = 0, N = Pattern.size(); J != N; ++J) {
    const Token &T = Pattern[J].T;
    Out.push_back(Pattern[J]);
    if (isMemberOrQualified(Pattern, J))
      continue;
    if (!packOf(T) || !namesPack(T))
      continue;
    SourceLocation Loc = T.getLocation();
    Out.push_back(patternPunctuator(tok::ellipsis, Loc));
    Out.push_back(patternPunctuator(tok::l_square, Loc));
    PatternToken Index;
    Index.T.startToken();
    PP.CreateString(std::to_string(I), Index.T, Loc, Loc);
    Index.T.setKind(tok::numeric_constant);
    Out.push_back(Index);
    Out.push_back(patternPunctuator(tok::r_square, Loc));
    for (size_t K = Out.size() - 4, E = Out.size(); K != E; ++K)
      if (K != E - 2)
        giveOwnLocation(Out[K].T, Loc);
  }
  for (size_t J = From, N = Out.size(); J != N; ++J) {
    if (I && Out[J].T.getLocation().isValid())
      giveOwnLocation(Out[J].T, Site);
    CopyTokens.insert(Out[J].T.getLocation());
  }
}

/// Records that the input of a macro call in a copy ends where the copy ends,
/// at \p End (and at the token after the last copy, \p After).
void PackPatternExpander::markCopyEnd(SourceLocation End,
                                      const PatternToken *After) {
  CopyEnds.insert(End);
  if (After)
    CopyEnds.insert(After->T.getLocation());
}

/// At the '...' In[I] after an operator: ( pattern op ... [op init] ), or
/// ( init op ... op pattern ), whose pattern starts at Out[Start]. Expands it
/// and moves \p I to its last token; false if it is not expanded.
bool PackPatternExpander::expandRightFold(ArrayRef<PatternToken> In, size_t &I,
                                          size_t Start,
                                          SmallVectorImpl<PatternToken> &Out) {
  SourceLocation Site = In[I].T.getLocation();
  const PatternToken *Next = I + 1 != In.size() ? &In[I + 1] : nullptr;
  PatternToken Op = Out.back();
  SmallVector<PatternToken, 16> Left(Out.begin() + Start, Out.end() - 1);
  bool Binary = Next && isFoldOperator(*Next);
  size_t End = Binary ? foldClose(In, I + 2) : I + 1;
  ArrayRef<PatternToken> Init(In.begin() + std::min(I + 2, End),
                              In.begin() + End);
  unsigned Size, InitSize;
  bool LeftExpands = expandable(Left, Size);
  // ( init op ... op pattern ): a left fold, the pattern on the right:
  // ((init op E0) op E1) ...
  if (Binary && !LeftExpands && expandable(Init, InitSize)) {
    Out.resize(Start);
    for (unsigned K = 0; K != InitSize; ++K)
      Out.push_back(patternPunctuator(tok::l_paren, Site));
    Out.append(Left.begin(), Left.end());
    for (unsigned K = 0; K != InitSize; ++K) {
      Out.push_back(Op);
      copyPattern(Init, K, Out, Site);
      Out.push_back(patternPunctuator(tok::r_paren, Site));
    }
    markCopyEnd(Op.T.getLocation(), nullptr);
    I = End - 1;
    return true;
  }
  if (!LeftExpands || (!Binary && !Size))
    return false;
  // E0 op (E1 op (... op (EN-1 [op init]))).
  Out.resize(Start);
  for (unsigned K = 0; K != Size; ++K) {
    copyPattern(Left, K, Out, Site);
    if (K + 1 != Size || Binary) {
      Out.push_back(Op);
      Out.push_back(patternPunctuator(tok::l_paren, Site));
    }
  }
  if (Binary)
    Out.append(Init.begin(), Init.end());
  for (unsigned K = 0; K + 1 < Size + Binary; ++K)
    Out.push_back(patternPunctuator(tok::r_paren, Site));
  markCopyEnd(Op.T.getLocation(), nullptr);
  I = End - 1;
  return true;
}

/// At the '...' In[I] of ( ... op pattern ): expands it to
/// (((E0) op E1) op ...) and moves \p I to its last token; false if it is not
/// expanded.
bool PackPatternExpander::expandLeftFold(ArrayRef<PatternToken> In, size_t &I,
                                         SmallVectorImpl<PatternToken> &Out) {
  SourceLocation Site = In[I].T.getLocation();
  PatternToken Op = In[I + 1];
  size_t End = foldClose(In, I + 2);
  ArrayRef<PatternToken> Pattern(In.begin() + I + 2, In.begin() + End);
  unsigned Size;
  if (!expandable(Pattern, Size) || !Size)
    return false;
  for (unsigned K = 0; K + 1 < Size; ++K)
    Out.push_back(patternPunctuator(tok::l_paren, Site));
  for (unsigned K = 0; K != Size; ++K) {
    if (K)
      Out.push_back(Op);
    copyPattern(Pattern, K, Out, Site);
    if (K)
      Out.push_back(patternPunctuator(tok::r_paren, Site));
  }
  markCopyEnd(Op.T.getLocation(), nullptr);
  I = End - 1;
  return true;
}

/// At the '...' In[I] of a list, pattern...: replaces the pattern with its
/// copies, separated by commas; with no element, the comma before or after
/// the expansion goes too (then \p I moves past the one after). False if it is
/// not expanded.
bool PackPatternExpander::expandList(ArrayRef<PatternToken> In, size_t &I,
                                     SmallVectorImpl<PatternToken> &Out) {
  SourceLocation Site = In[I].T.getLocation();
  const PatternToken *Next = I + 1 != In.size() ? &In[I + 1] : nullptr;
  size_t Start = patternStart(Out);
  SmallVector<PatternToken, 16> Pattern(Out.begin() + Start, Out.end());
  unsigned Size;
  if (Pattern.empty() || !expandable(Pattern, Size))
    return false;
  Out.resize(Start);
  for (unsigned K = 0; K != Size; ++K) {
    if (K)
      Out.push_back(patternPunctuator(tok::comma, Site));
    copyPattern(Pattern, K, Out, Site);
  }
  markCopyEnd(Site, Next);
  if (!Size) {
    if (!Out.empty() && Out.back().T.is(tok::comma))
      Out.pop_back();
    else if (Next && Next->T.is(tok::comma))
      ++I;
  }
  return true;
}

SmallVector<Token, 128> PackPatternExpander::expand() {
  SmallVector<PatternToken, 128> In = markTemplateArguments();
  SmallVector<PatternToken, 128> Out;
  for (size_t I = 0, N = In.size(); I != N; ++I) {
    const PatternToken &X = In[I];
    const PatternToken *Next = I + 1 != N ? &In[I + 1] : nullptr;
    // Not an expansion: pack indexing P...[i], a pack declarator.
    if (X.T.isNot(tok::ellipsis) ||
        (Next && Next->T.isOneOf(tok::l_square, tok::identifier))) {
      Out.push_back(X);
      continue;
    }
    // A fold has an operator next to the '...'; an operator before it that is
    // not right after the operand of a fold ends a list pattern.
    size_t Start = 0;
    bool RightFold = false;
    if (!Out.empty() && isFoldOperator(Out.back())) {
      Start = patternStart(ArrayRef(Out).drop_back());
      RightFold = Start && Out[Start - 1].T.is(tok::l_paren);
    }
    bool LeftFold = !RightFold && !Out.empty() &&
                    Out.back().T.is(tok::l_paren) && Next &&
                    isFoldOperator(*Next);
    bool Expanded = RightFold  ? expandRightFold(In, I, Start, Out)
                    : LeftFold ? expandLeftFold(In, I, Out)
                               : expandList(In, I, Out);
    if (!Expanded)
      Out.push_back(X);
  }
  SmallVector<Token, 128> Result;
  for (const PatternToken &X : Out)
    Result.push_back(X.T);
  return Result;
}

void TokenInjectionParser::expandPackPatterns(SmallVectorImpl<Token> &Toks,
                                              ArrayRef<ParmVarDecl *> Params,
                                              bool Statement) {
  if (llvm::none_of(Toks, [](const Token &T) { return T.is(tok::ellipsis); }))
    return;
  // The uses of names, for telling a pack from a name the tokens declare.
  // (Of a statement: the names declared before it are known to Sema.)
  auto ScanUses = [&] {
    PackPatternExpander::UseMap Uses;
    // The walk only reads: its macro calls stay tokens (not yet copied for an
    // element), and what it cannot parse is no diagnostic.
    llvm::SaveAndRestore NoCalls(NoSplice, true);
    DiagnosticsEngine &Diags = P.PP.getDiagnostics();
    bool Quiet = Diags.getSuppressAllDiagnostics();
    Diags.setSuppressAllDiagnostics(true);
    llvm::scope_exit Loud([&] { Diags.setSuppressAllDiagnostics(Quiet); });
    // A statement is walked as a block.
    SmallVector<Token, 64> Block;
    if (Statement) {
      Block.push_back(punctuatorAt(tok::l_brace, Toks.front().getLocation()));
      Block.append(Toks.begin(), Toks.end());
      Block.push_back(punctuatorAt(tok::r_brace, Toks.back().getLocation()));
    }
    scanKeptBody(
        Statement ? ArrayRef<Token>(Block) : ArrayRef<Token>(Toks),
        [&](const Token &U, bool Local) { Uses[U.getLocation()] = Local; },
        [](SourceLocation) {});
    return Uses;
  };
  SmallVector<Token, 128> Expanded =
      PackPatternExpander(P, P.PP, Toks, Params, ScanUses, PackCopyTokens,
                          PackCopyEnds)
          .expand();
  Toks.assign(Expanded.begin(), Expanded.end());
}

namespace {
/// What memberFunctionBodies has read of the member declaration being read.
struct MemberDeclState {
  bool Params = false, Equal = false, Head = false, Trailing = false;

  /// Notes the token \p T, at the declaration's own level (not '{').
  void note(const Token &T) {
    if (T.is(tok::l_paren))
      Params = true;
    else if (T.is(tok::equal))
      Equal = true;
    else if (T.isOneOf(tok::kw_class, tok::kw_struct, tok::kw_union) && !Params)
      Head = true;
    else if (T.is(tok::kw_enum) && !Params)
      Equal = true; // its enumerators: no member list
    else if (T.isOneOf(tok::arrow, tok::kw_requires))
      Trailing = true;
  }
};
} // namespace

/// The index of the bracket that closes the one at \p I, or Toks.size().
static size_t matchingClose(ArrayRef<Token> Toks, size_t I) {
  unsigned Depth = 0;
  for (size_t N = Toks.size(); I != N; ++I) {
    Depth += isOpenBracket(Toks[I]);
    Depth -= isCloseBracket(Toks[I]);
    if (!Depth)
      return I;
  }
  return Toks.size();
}

/// Whether the '{' at \p I follows a name or a template-id, so opens an
/// initializer (a member's, or a ctor-initializer's): not after 'override'
/// or 'final'.
static bool followsName(ArrayRef<Token> Toks, size_t I) {
  if (!I)
    return false;
  const Token &Prev = Toks[I - 1];
  return Prev.isOneOf(tok::greater, tok::greatergreater) ||
         (Prev.is(tok::identifier) &&
          !Prev.getIdentifierInfo()->isStr("override") &&
          !Prev.getIdentifierInfo()->isStr("final"));
}

/// Whether the ':' at \p I ends an access specifier.
static bool isAccessSpecifierColon(ArrayRef<Token> Toks, size_t I) {
  return Toks[I].is(tok::colon) && I &&
         Toks[I - 1].isOneOf(tok::kw_public, tok::kw_private,
                             tok::kw_protected);
}

/// The '{' and '}' of the bodies of the member functions defined in \p Toks,
/// a member list, and in the member lists of the classes it defines: at a
/// member list's level, a '{' after a declarator with parameters, not after
/// '=' (an initializer); one right after a name or a template-id opens an
/// initializer (a member's, or a ctor-initializer's), unless the name is
/// 'override' or 'final', or the declaration has a trailing return type or
/// a requires-clause. A '{' in a class head opens a member list.
static SmallVector<std::pair<size_t, size_t>, 8>
memberFunctionBodies(ArrayRef<Token> Toks) {
  SmallVector<std::pair<size_t, size_t>, 8> Bodies;
  // The member declaration being read, at each member list's level.
  SmallVector<MemberDeclState, 4> Lists(1);
  for (size_t I = 0, N = Toks.size(); I != N; ++I) {
    const Token &T = Toks[I];
    MemberDeclState &D = Lists.back();
    if (T.is(tok::semi) || isAccessSpecifierColon(Toks, I)) {
      D = MemberDeclState();
      continue;
    }
    if (T.is(tok::r_brace)) {
      // The end of a nested member list; its class's declaration goes on.
      if (Lists.size() == 1)
        break;
      Lists.pop_back();
      continue;
    }
    if (T.is(tok::l_brace) && D.Head && !D.Params && !D.Equal) {
      Lists.emplace_back();
      continue;
    }
    if (T.is(tok::l_brace) && D.Params && !D.Equal && !D.Head &&
        (!followsName(Toks, I) || D.Trailing)) {
      size_t Close = matchingClose(Toks, I);
      if (Close == N)
        break;
      Bodies.push_back({I, Close});
      I = Close;
      D = MemberDeclState();
      continue;
    }
    D.note(T);
    // A group within the declaration is skipped.
    if (isOpenBracket(T)) {
      I = matchingClose(Toks, I);
      if (I == N)
        break;
    }
  }
  return Bodies;
}

void TokenInjectionParser::expandPacksOfStatement() {
  PackStatementBody *Packs = PackStatements;
  SourceLocation Loc = P.Tok.getLocation();
  if (!Packs || !Packs->Body.contains(Loc) || Packs->Expanded.contains(Loc))
    return;
  // The statement's own tokens: of one with a header (for, if, switch, a
  // while), the header; of a label, up to its ':'; of a block, an 'else',
  // 'do', 'try' or a static block, none (its statements are statements);
  // else up to its ';'. The token after them is read too (After).
  const Token First = P.Tok;
  if (First.isOneOf(tok::l_brace, tok::kw_else, tok::kw_do, tok::kw_try) ||
      (First.isOneOf(tok::kw_static, tok::kw_consteval) &&
       P.NextToken().is(tok::l_brace)))
    return;
  bool Header =
      First.isOneOf(tok::kw_for, tok::kw_if, tok::kw_while, tok::kw_switch);
  bool Label = First.isOneOf(tok::kw_case, tok::kw_default) ||
               (First.is(tok::identifier) && P.NextToken().is(tok::colon));
  SmallVector<Token, 32> Stmt{First};
  std::optional<Token> After;
  for (unsigned Depth = 0;;) {
    Token T;
    P.PP.Lex(T);
    bool Opens = T.isOneOf(tok::l_paren, tok::l_square, tok::l_brace);
    bool Closes = T.isOneOf(tok::r_paren, tok::r_square, tok::r_brace);
    if (T.is(tok::eof) || (Closes && !Depth) ||
        (Header && !Depth && !Opens &&
         !T.isOneOf(tok::exclaim, tok::kw_constexpr, tok::kw_consteval))) {
      After = T;
      break;
    }
    Stmt.push_back(T);
    Depth += Opens;
    Depth -= Closes;
    if (!Depth && (Header ? Closes : T.is(Label ? tok::colon : tok::semi)))
      break;
  }
  for (const Token &T : Stmt)
    Packs->Expanded.insert(T.getLocation());
  if (llvm::any_of(Stmt, [](const Token &T) { return T.is(tok::ellipsis); })) {
    SourceLocation Last = Stmt.back().getLocation();
    expandPackPatterns(Stmt, {}, /*Statement=*/true);
    // The tokens read now, for the receiver of a macro call in them (the
    // stream then goes on after the statement's last token).
    logInjectedTokens(Stmt);
    if (LogInjected)
      InjectedLog.back().ReplacedEnd = Last;
  }
  if (After)
    Stmt.push_back(*After);
  auto Buf = std::make_unique<Token[]>(Stmt.size());
  llvm::copy(Stmt, Buf.get());
  P.PP.EnterTokenStream(std::move(Buf), Stmt.size(),
                        /*DisableMacroExpansion=*/true, /*IsReinject=*/true);
  P.PP.Lex(P.Tok);
}

void TokenInjectionParser::ReadTemplateBodyAtInstantiation(
    FunctionDecl *FD, ArrayRef<Token> Toks, const InjectionSite &At) {
  // (As ReadClassMembersAtInstantiation.)
  HideDecorators Hidden(*this);
  // Modelled on parseFunctionBody (set_body) and ParseLateTemplatedFuncDef.
  InjectedParseScope IPS(*this, At.TemplateDepth, At.Loc);
  DeclContext *LexicalParent = FD->getLexicalParent();
  Sema::ContextRAII SavedContext(P.Actions, LexicalParent);
  // A lambda's body sees the names of the function it is in.
  IPS.enterSite(LexicalParent, At, /*LocalFrames=*/isLambdaCallOperator(FD));
  // The packs of the body's statements are expanded as each is read
  // (expandPacksOfStatement); those of a ctor-initializer, before the
  // body's '{' (a '{' after a name or a template-id opens an initializer),
  // first.
  size_t Open = 0;
  for (unsigned Depth = 0; Open != Toks.size(); ++Open) {
    const Token &T = Toks[Open];
    if (T.is(tok::l_brace) && !Depth &&
        !(Open && Toks[Open - 1].isOneOf(tok::identifier, tok::greater,
                                         tok::greatergreater)))
      break;
    if (T.isOneOf(tok::l_paren, tok::l_square, tok::l_brace))
      ++Depth;
    else if (T.isOneOf(tok::r_paren, tok::r_square, tok::r_brace))
      --Depth;
  }
  SmallVector<Token, 128> Body(Toks.begin(), Toks.begin() + Open);
  expandPackPatterns(Body, FD->parameters());
  Body.append(Toks.begin() + Open, Toks.end());
  PackStatementBody Packs;
  if (llvm::any_of(Toks.drop_front(Open),
                   [](const Token &T) { return T.is(tok::ellipsis); }))
    for (const Token &T : Toks.drop_front(Open))
      Packs.Body.insert(T.getLocation());
  llvm::SaveAndRestore InBody(PackStatements,
                              Packs.Body.empty() ? nullptr : &Packs);
  IPS.enterTokens(Body);
  {
    Parser::ParseScope FnScope(&P, Scope::FnScope | Scope::DeclScope |
                                       Scope::CompoundStmtScope);
    Sema::FPFeaturesStateRAII SaveFPFeatures(P.Actions);
    Decl *D = P.Actions.ActOnStartOfFunctionDef(P.getCurScope(), FD);
    P.ParseFunctionBody(D, FnScope);
  }
  IPS.finishUnit(diag::err_ti_unexpected_injected_token);
}

SmallVector<Token, 64> TokenInjectionParser::classBodyWithPacksExpanded(
    ArrayRef<Token> Bases, ArrayRef<Token> Toks, SourceRange Braces,
    PackStatementBody &Packs) {
  SmallVector<Token, 64> Body(Bases.begin(), Bases.end());
  Body.push_back(punctuatorAt(tok::l_brace, Braces.getBegin()));
  // The packs of the member functions' bodies are expanded a statement at
  // a time, as each is read (expandPacksOfStatement); the rest first.
  SmallVector<std::pair<size_t, size_t>, 8> Bodies = memberFunctionBodies(Toks);
  size_t From = 0;
  for (auto [Open, Close] : Bodies) {
    Body.append(Toks.begin() + From, Toks.begin() + Open + 1);
    for (size_t I = Open + 1; I != Close; ++I)
      Packs.Body.insert(Toks[I].getLocation());
    From = Close;
  }
  Body.append(Toks.begin() + From, Toks.end());
  Body.push_back(punctuatorAt(tok::r_brace, Braces.getEnd()));
  expandPackPatterns(Body);
  if (Bodies.empty())
    return Body;
  // Each body back after its '{' (no pattern holds a function body).
  SmallVector<Token, 64> Whole;
  size_t Next = 0;
  for (const Token &T : Body) {
    Whole.push_back(T);
    if (Next != Bodies.size() && T.is(tok::l_brace) &&
        T.getLocation() == Toks[Bodies[Next].first].getLocation()) {
      Whole.append(Toks.begin() + Bodies[Next].first + 1,
                   Toks.begin() + Bodies[Next].second);
      ++Next;
    }
  }
  return Whole;
}

void TokenInjectionParser::ReadClassMembersAtInstantiation(
    CXXRecordDecl *Copy, ArrayRef<Token> Bases, ArrayRef<Token> Toks,
    const InjectionSite &At, SourceRange Braces) {
  // (A declaration being parsed, whose name needed the specialization, does
  // not take what the members are decorated with.)
  HideDecorators Hidden(*this);
  // As ParseClassSpecifier parses a class body, in the scopes of the
  // template.
  InjectedParseScope IPS(*this, At.TemplateDepth, At.Loc);
  DeclContext *Parent = Copy->getDeclContext();
  // The class is defined in its lexical context (a member class defined out
  // of its class: the namespace).
  Sema::ContextRAII SavedContext(P.Actions, Copy->getLexicalParent());
  EnterExpressionEvaluationContext EvalContext(
      P.Actions, Sema::ExpressionEvaluationContext::PotentiallyEvaluated);
  // The members are not part of the expression that needed the class (a
  // static_assert's condition, a consteval function's body): the immediate
  // invocations in their initializers are their own.
  P.Actions.currentEvaluationContext().InImmediateFunctionContext = false;
  P.Actions.currentEvaluationContext().InImmediateEscalatingFunctionContext =
      false;
  IPS.enterSite(Parent, At, /*LocalFrames=*/false);
  PackStatementBody Packs;
  SmallVector<Token, 64> Body =
      classBodyWithPacksExpanded(Bases, Toks, Braces, Packs);
  llvm::SaveAndRestore InBodies(PackStatements,
                                Packs.Body.empty() ? nullptr : &Packs);
  IPS.enterTokens(Body);
  if (LogInjected)
    InjectedLog.back().Written = true;
  DeclSpec::TST TagType = Copy->isUnion()    ? DeclSpec::TST_union
                          : Copy->isStruct() ? DeclSpec::TST_struct
                                             : DeclSpec::TST_class;
  ParsedAttributes Attrs(P.AttrFactory);
  P.ParseCXXMemberSpecification(Copy->getLocation(), SourceLocation(), Attrs,
                                TagType, Copy);
  IPS.finishUnit(diag::err_ti_unexpected_injected_token);
}

void TokenInjectionParser::ReadOutOfClassDefinition(ArrayRef<Token> Toks,
                                                    const InjectionSite &At) {
  // As parseDeclarationSeq parses declarations injected into a namespace.
  InjectedParseScope IPS(*this, At.TemplateDepth, At.Loc);
  DeclContext *NS = At.Context;
  Sema::ContextRAII SavedContext(P.Actions, NS);
  EnterExpressionEvaluationContext EvalContext(
      P.Actions, Sema::ExpressionEvaluationContext::PotentiallyEvaluated);
  IPS.enterSite(NS, At, /*LocalFrames=*/false);
  IPS.enterTokens(Toks);
  if (LogInjected)
    InjectedLog.back().Written = true;
  ParsedAttributes DeclAttrs(P.AttrFactory);
  ParsedAttributes DeclSpecAttrs(P.AttrFactory);
  Parser::DeclGroupPtrTy G =
      P.ParseExternalDeclaration(DeclAttrs, DeclSpecAttrs);
  if (G && !CheckingWellFormed)
    P.Actions.getASTConsumer().HandleTopLevelDecl(G.get());
  IPS.finishUnit(diag::err_ti_unexpected_injected_token);
}

void TokenInjectionParser::parseInitializer(InjectedParseScope &IPS,
                                            ArrayRef<Token> Toks,
                                            const InjectionContext &Ctx,
                                            bool ReachConsumerWithEnclosing) {
  // Modelled on Parser::ParseDeclarationAfterDeclaratorAndAttributes and
  // Sema::InstantiateVariableInitializer.
  if (auto *Field = dyn_cast<FieldDecl>(Ctx.Owner)) {
    parseMemberInitializer(IPS, Toks, Ctx, Field);
    return;
  }
  auto *Var = cast<VarDecl>(Ctx.Owner);
  assert(!isa<ParmVarDecl>(Var) && "a default argument is not parsed here");
  Sema &Actions = P.Actions;
  DeclContext *DC = Var->getDeclContext();
  Sema::ContextRAII SavedContext(Actions, DC);
  // A local variable: with the names visible at it
  // (SemaTokenInjection::addLocalFrame).
  IPS.enterSite(DC, Ctx, /*LocalFrames=*/Var->isLocalVarDecl());
  IPS.enterTokens(Toks);

  if (IPS.atEnd()) {
    Actions.ActOnUninitializedDecl(Var);
  } else {
    bool Entered = !Var->isInvalidDecl();
    if (Entered)
      Actions.ActOnCXXEnterDeclInitializer(/*S=*/nullptr, Var);
    ExprResult Init;
    bool DirectInit = true;
    if (P.Tok.is(tok::equal)) {
      P.ConsumeToken();
      DirectInit = false;
      Init = P.ParseInitializer(Var);
    } else if (P.Tok.isOneOf(tok::l_paren, tok::l_brace)) {
      Init = IPS.parseParenOrBraceInit(/*AllowEmptyParens=*/false);
    } else {
      P.Diag(P.Tok, diag::err_expected_either) << tok::equal << tok::l_brace;
      IPS.skipRest();
      Init = ExprError();
    }
    if (Init.isInvalid())
      Actions.ActOnInitializerError(Var);
    else
      Actions.AddInitializerToDecl(Var, Init.get(), DirectInit);
    if (Entered)
      Actions.ActOnCXXExitDeclInitializer(/*S=*/nullptr, Var);
  }
  IPS.finishUnit(diag::err_ti_unexpected_injected_token);
  // (A local variable is emitted with its function: of a specialization,
  // whose body is being instantiated; a variable of a template, whose
  // initializer is read as template code, with its specializations.)
  if (!ReachConsumerWithEnclosing && !Var->isLocalVarDecl() &&
      !Var->isTemplated())
    Actions.getASTConsumer().HandleTopLevelDecl(DeclGroupRef(Var));
}

void TokenInjectionParser::parseMemberInitializer(InjectedParseScope &IPS,
                                                  ArrayRef<Token> Toks,
                                                  const InjectionContext &Ctx,
                                                  FieldDecl *Field) {
  // Modelled on Parser::ParseLexedMemberInitializer and
  // Sema::InstantiateInClassInitializer.
  Sema &Actions = P.Actions;
  auto *RD = cast<CXXRecordDecl>(Field->getParent());
  Sema::ContextRAII SavedContext(Actions, RD);
  IPS.enterSite(RD, Ctx, /*LocalFrames=*/false);
  IPS.enterTokens(Toks);
  Sema::CXXThisScopeRAII ThisScope(Actions, RD, Qualifiers());
  Actions.ActOnStartCXXInClassMemberInitializer();
  SourceLocation EqualLoc;
  ExprResult Init;
  if (P.Tok.isOneOf(tok::equal, tok::l_brace)) {
    Init = P.ParseCXXMemberInitializer(Field, /*IsFunction=*/false, EqualLoc);
  } else {
    P.Diag(P.Tok, diag::err_expected_either) << tok::equal << tok::l_brace;
    IPS.skipRest();
    Init = ExprError();
  }
  Actions.ActOnFinishCXXInClassMemberInitializer(Field, EqualLoc, Init);
  IPS.finishUnit(diag::err_ti_unexpected_injected_token);
}

void TokenInjectionParser::parseMemInitializer(InjectedParseScope &IPS,
                                               ArrayRef<Token> Toks,
                                               const InjectionContext &Ctx,
                                               InjectedResult &Result) {
  // Modelled on Parser::ParseMemInitializer.
  IPS.enterSite(Ctx.Context, Ctx, /*LocalFrames=*/true);
  IPS.enterTokens(Toks);
  ExprResult Init;
  if (P.Tok.isOneOf(tok::l_paren, tok::l_brace)) {
    Init = IPS.parseParenOrBraceInit(/*AllowEmptyParens=*/true);
  } else {
    P.Diag(P.Tok, diag::err_expected_either) << tok::l_paren << tok::l_brace;
    IPS.skipRest();
    Init = ExprError();
  }
  if (!IPS.finishUnit(diag::err_ti_unexpected_injected_token))
    Init = ExprError();
  if (Init.isInvalid())
    IPS.setFailed();
  Result.Expr = Init;
}

void TokenInjectionParser::parseExpressionList(InjectedParseScope &IPS,
                                               ArrayRef<Token> Toks,
                                               const InjectionContext &Ctx,
                                               InjectedResult &Result) {
  IPS.enterSite(Ctx.Context, Ctx, /*LocalFrames=*/true);
  IPS.enterTokens(Toks);
  Parser::ExprVector Exprs;
  if (!IPS.atEnd() && P.ParseExpressionList(Exprs))
    IPS.setFailed();
  if (IPS.finishUnit(diag::err_ti_unexpected_injected_token))
    Result.Exprs.append(Exprs.begin(), Exprs.end());
}

// The arguments and the expansion of an expression macro
// (ParseMacroCall.cpp).
/// Whether the error \p ID is one that members declared later in the class
/// could remove: a name not declared yet, an overload set or a type still
/// incomplete.
static bool isRemovableByLaterMembers(unsigned ID) {
  switch (ID) {
  case diag::err_undeclared_var_use:
  case diag::err_undeclared_var_use_suggest:
  case diag::err_undeclared_use:
  case diag::err_undeclared_use_suggest:
  case diag::err_unknown_typename:
  case diag::err_unknown_typename_suggest:
  case diag::err_no_member:
  case diag::err_no_member_suggest:
  case diag::err_no_member_overloaded_arrow:
  case diag::err_no_member_template:
  case diag::err_no_member_template_suggest:
  case diag::err_ovl_no_viable_function_in_call:
  case diag::err_ovl_no_viable_member_function_in_call:
  case diag::err_ovl_ambiguous_call:
  case diag::err_ovl_ambiguous_member_call:
  case diag::err_ovl_no_viable_oper:
  case diag::err_ovl_ambiguous_oper_unary:
  case diag::err_ovl_ambiguous_oper_binary:
  case diag::err_ovl_no_viable_object_call:
  case diag::err_ovl_no_viable_subscript:
  case diag::err_ovl_no_viable_function_in_init:
  case diag::err_ovl_ambiguous_init:
  case diag::err_incomplete_type:
  case diag::err_incomplete_member_access:
  case diag::err_incomplete_nested_name_spec:
  case diag::err_typecheck_incomplete_tag:
    return true;
  default:
    return false;
  }
}

/// Whether \p D is \p Class or is declared in it.
static bool isInClass(const Decl *D, const CXXRecordDecl *Class) {
  if (!D)
    return false;
  if (D == Class)
    return true;
  const DeclContext *DC =
      isa<DeclContext>(D) ? cast<DeclContext>(D) : D->getDeclContext();
  return DC && Class->Encloses(DC);
}

/// Whether \p T, through references, pointers, arrays and member pointers,
/// is a type of \p Class or of a class in it.
static bool isTypeInClass(QualType T, const CXXRecordDecl *Class) {
  if (T.isNull())
    return false;
  T = T.getNonReferenceType();
  while (T->isPointerType() || T->isArrayType() || T->isMemberPointerType())
    T = T->isPointerType() ? T->getPointeeType()
        : T->isArrayType() ? QualType(T->getArrayElementTypeNoTypeQual(), 0)
                           : T->getAs<MemberPointerType>()->getPointeeType();
  return isInClass(T->getAsTagDecl(), Class);
}

static QualType opaqueType(intptr_t Raw) {
  return QualType::getFromOpaquePtr(reinterpret_cast<void *>(Raw));
}

/// Whether the argument \p I of \p Info names \p Class, a member of it or one
/// of its types.
static bool argumentIsInClass(const Diagnostic &Info, unsigned I,
                              const CXXRecordDecl *Class) {
  switch (Info.getArgKind(I)) {
  case DiagnosticsEngine::ak_qualtype:
    return isTypeInClass(opaqueType(Info.getRawArg(I)), Class);
  case DiagnosticsEngine::ak_qualtype_pair: {
    const auto *TD =
        reinterpret_cast<const TemplateDiffTypes *>(Info.getRawArg(I));
    return isTypeInClass(opaqueType(TD->FromType), Class) ||
           isTypeInClass(opaqueType(TD->ToType), Class);
  }
  case DiagnosticsEngine::ak_nameddecl:
    return isInClass(reinterpret_cast<const NamedDecl *>(Info.getRawArg(I)),
                     Class);
  case DiagnosticsEngine::ak_declcontext:
    return isInClass(
        Decl::castFromDeclContext(
            reinterpret_cast<const DeclContext *>(Info.getRawArg(I))),
        Class);
  default:
    return false;
  }
}

/// Whether members declared later in the class being defined \p Class could
/// remove the error \p Info: by its kind, or because it names the class or
/// its members.
static bool laterMembersCouldRemove(const Diagnostic &Info,
                                    const CXXRecordDecl *Class) {
  if (isRemovableByLaterMembers(Info.getID()))
    return true;
  for (unsigned I = 0, N = Info.getNumArgs(); I != N; ++I)
    if (argumentIsInClass(Info, I, Class))
      return true;
  return false;
}

namespace {
/// The diagnostics of an is_well_formed parse, which are withheld:
/// an error counts if the parser had not passed the cut-off token when it was
/// reported. An error inside a template instantiation that the parse caused
/// is an error of the program (as in a requires-expression): it is kept, with
/// its notes, and reported after the parse.
class WellFormedDiagnostics final : public DiagnosticConsumer {
public:
  WellFormedDiagnostics(const TokenInjectionParser &TIP, Sema &S)
      : TIP(TIP), S(S), Depth(S.CodeSynthesisContexts.size()) {}

  /// An error that counts was reported.
  bool Error = false;
  /// The errors inside instantiations, with their notes.
  std::vector<StoredDiagnostic> Hard;

  void HandleDiagnostic(DiagnosticsEngine::Level Level,
                        const Diagnostic &Info) override {
    DiagnosticConsumer::HandleDiagnostic(Level, Info);
    if (Level == DiagnosticsEngine::Note) {
      if (LastHard)
        Hard.emplace_back(Level, Info);
      return;
    }
    LastHard = false;
    if (Level < DiagnosticsEngine::Error)
      return;
    // The injection nesting limit is an error of the program, as an error
    // inside an instantiation is.
    if (S.CodeSynthesisContexts.size() > Depth ||
        Info.getID() == diag::err_ti_expansion_depth) {
      LastHard = true;
      Hard.emplace_back(Level, Info);
      return;
    }
    if (TIP.pastCutOff())
      return;
    // A name not declared, right before the cut-off: it may still become the
    // name of a function found by argument-dependent lookup (`f` + `(x)`).
    unsigned ID = Info.getID();
    if (TIP.atCutOffToken() && (ID == diag::err_undeclared_var_use ||
                                ID == diag::err_undeclared_var_use_suggest))
      return;
    // In the complete-class contexts of a class being defined: an
    // error that members declared later could remove (a name not declared
    // yet, an overload set or the class still incomplete, the class and its
    // members) does not count; when unsure, it does not.
    if (const CXXRecordDecl *Class = TIP.trialLateClass();
        Class && laterMembersCouldRemove(Info, Class))
      return;
    Error = true;
  }

private:
  const TokenInjectionParser &TIP;
  Sema &S;
  size_t Depth;
  bool LastHard = false;
};

/// The code completion consumer while an is_well_formed parse reaches its
/// cut-off token: the parser asks Sema to complete there, and nothing is
/// wanted (no globals, macros or external declarations are collected).
class NullCompletion final : public CodeCompleteConsumer {
public:
  NullCompletion()
      : CodeCompleteConsumer(options()),
        Info(std::make_shared<GlobalCodeCompletionAllocator>()) {}
  CodeCompletionAllocator &getAllocator() override {
    return Info.getAllocator();
  }
  CodeCompletionTUInfo &getCodeCompletionTUInfo() override { return Info; }

private:
  static CodeCompleteOptions options() {
    CodeCompleteOptions O;
    O.IncludeGlobals = false;
    O.IncludeMacros = false;
    O.LoadExternal = false;
    return O;
  }
  CodeCompletionTUInfo Info;
};
} // namespace

bool TokenInjectionParser::atCutOffToken() const {
  return CutOffParse && InnermostParse == CutOffParse &&
         P.Tok.is(tok::code_completion);
}

bool TokenInjectionParser::pastCutOff() const {
  return CutOffParse && InnermostParse == CutOffParse && CutOffParse->atEnd();
}

/// A session of well-formedness trials: what BeginWellFormedTrials saved.
struct TokenInjectionParser::TrialSession {
  TrialSession(TokenInjectionParser &TIP, Sema &S) : Diagnostics(TIP, S) {}
  DeclContext *Place = nullptr;
  bool InPlace = false;
  /// The block is (consteval { }): the tokens are an expression.
  bool Expression = false;
  const InjectionSite *InstantiationSite = nullptr;
  AccessSpecifier Access = AS_none;
  WellFormedDiagnostics Diagnostics;
  NullCompletion Completion;
  DiagnosticConsumer *PrevClient = nullptr;
  std::unique_ptr<DiagnosticConsumer> PrevOwner;
  DiagnosticsEngine::ErrorState Errors;
  bool SavedChecking = false;
  const InjectedParseScope *SavedCutOff = nullptr;
  bool SavedAtBoundary = false;
  CodeCompleteConsumer *SavedCompleter = nullptr;
  DeclContext *SavedContext = nullptr;
  size_t SavedFunctionScopes = 0;
};

void TokenInjectionParser::BeginWellFormedTrials(const InjectionSource &Source,
                                                 DeclContext *Place,
                                                 SourceRange Site) {
  Sema &S = P.Actions;
  auto T = std::make_unique<TrialSession>(*this, S);
  T->Place = Place;
  T->Expression = Source.Block && Source.Block->getLocation() == ParenBlockLoc;
  // A consteval block's tokens follow it where the parser is, as do those of
  // a decorator of a local class (in its block); elsewhere (a
  // decorator in a namespace, a block of a template instantiation) the site
  // is rebuilt.
  // (In a kept body read at an instantiation, Sema's context while the
  // block runs is the specialization; the body is read into the pattern.)
  if ((Source.Block || Place->isFunctionOrMethod()) &&
      (S.CurContext == Place ||
       S.TokenInjection().templateBodyBeingRead(S.CurContext) == Place))
    for (Scope *Sc = P.getCurScope(); Sc && !T->InPlace; Sc = Sc->getParent())
      T->InPlace = Sc->getEntity() == Place;
  // At a template instantiation: the site of the consteval block, whose
  // frames name the locals before it and bind the template parameters.
  if (!T->InPlace)
    T->InstantiationSite = S.TokenInjection().getInstantiationSite(Place);
  // In the copy a specialization's member list is read into: that read's
  // site, the parameters bound to the arguments.
  if (!T->InPlace && !T->InstantiationSite && Source.Block)
    if (auto *RD = dyn_cast<CXXRecordDecl>(Source.Block->getDeclContext())) {
      const InjectionSite *Bound;
      if (S.TokenInjection().classMembersBeingRead(RD, Bound) == Place)
        T->InstantiationSite = Bound;
    }
  if (auto *RD = dyn_cast<CXXRecordDecl>(Place)) {
    T->Access = Source.Block ? Source.Block->getAccess() : AS_none;
    if (T->Access == AS_none)
      T->Access = RD->isClass() ? AS_private : AS_public;
  }
  DiagnosticsEngine &Diags = P.Diags;
  T->PrevClient = Diags.getClient();
  T->PrevOwner = Diags.takeClient();
  T->Errors = Diags.getErrorState();
  Diags.setClient(&T->Diagnostics, /*ShouldOwnClient=*/false);
  T->SavedChecking = std::exchange(CheckingWellFormed, true);
  T->SavedCutOff = CutOffParse;
  T->SavedAtBoundary = CutOffAtBoundary;
  T->SavedCompleter =
      std::exchange(S.CodeCompletion().CodeCompleter, &T->Completion);
  // A construct the cut-off leaves open (a class, namespace or function body)
  // is not finished: its context and function scope are left behind.
  T->SavedContext = S.CurContext;
  T->SavedFunctionScopes = S.FunctionScopes.size();
  TrialSessions.push_back(std::move(T));
}

SmallVector<Token, 64>
TokenInjectionParser::trialTokens(ArrayRef<sema::PendingInjection> Before,
                                  const TokenSequence *Seq, SourceRange Site,
                                  unsigned Depth) {
  SmallVector<Token, 64> Toks;
  auto Add = [&](const TokenSequence *TS, SourceRange At) {
    SmallVector<Token, 32> V;
    if (beginInjection(/*Target=*/nullptr, TS, At, V,
                       SrcMgr::ExpansionKind::Injection, Depth))
      Toks.append(V.begin(), V.end());
  };
  for (const sema::PendingInjection &E : Before)
    Add(E.Seq, E.Site);
  if (Seq)
    Add(Seq, Site);
  return Toks;
}

void TokenInjectionParser::parseTrialTokens(TrialSession &T,
                                            ArrayRef<Token> Toks,
                                            const InjectionContext &Ctx,
                                            bool InKeptBody) {
  Sema &S = P.Actions;
  InjectedResult Result;
  // The tokens of a (consteval { }) are read as the expression it becomes.
  if (T.Expression) {
    ParseInjected(InjectedPosition::Expression, Toks, Ctx, Result);
    return;
  }
  if (auto *RD = dyn_cast<CXXRecordDecl>(T.Place)) {
    // Members of the class being defined, at the access of the block.
    if (sema::OpenClass *OC = S.OpenEntity().getOpenClass(RD)) {
      // In a specialization, the names of the template parameters are bound
      // to the arguments (as for the tokens the block injects).
      InjectionSite At;
      if (T.InstantiationSite)
        At = *T.InstantiationSite;
      At.Context = RD;
      At.Loc = Ctx.Loc;
      S.OpenEntity().addMembers(*OC, Toks, At, T.Access);
    }
    return;
  }
  ParseInjected(T.Place->isFunctionOrMethod()
                    ? InjectedPosition::StatementSeq
                    : InjectedPosition::DeclarationSeq,
                Toks, Ctx, Result);
  // Into a kept body read at an instantiation: checked as at it too.
  if (InKeptBody && !T.Diagnostics.Error && !Result.Stmts.empty() &&
      !S.TokenInjection().checkWithKnownArguments(Result.Stmts))
    T.Diagnostics.Error = true;
}

bool TokenInjectionParser::endTrial(TrialSession &T) {
  Sema &S = P.Actions;
  PendingCutOff = false;
  // Open: the parse did not end at a boundary of what it parsed.
  bool Open = !CutOffAtBoundary || S.CurContext != T.SavedContext ||
              S.FunctionScopes.size() != T.SavedFunctionScopes;
  while (S.FunctionScopes.size() > T.SavedFunctionScopes)
    S.PopFunctionScopeInfo();
  S.CurContext = T.SavedContext;
  return Open;
}

sema::TokenInjectionHandler::WellFormedTrial
TokenInjectionParser::RunWellFormedTrial(
    ArrayRef<sema::PendingInjection> Before, const TokenSequence *Seq,
    SourceRange Site) {
  Sema &S = P.Actions;
  TrialSession &T = *TrialSessions.back();
  // A check nested in the tokens of a check counts toward -fexpansion-depth.
  unsigned Depth = nestingDepth(Site.getBegin()) + TrialSessions.size();
  if (unsigned Max = P.getLangOpts().ExpansionDepth; Max && Depth > Max) {
    P.Diag(Site.getBegin(), diag::err_ti_expansion_depth) << Max;
    return {false, false};
  }
  // What the evaluation queued for this place so far, then the tokens.
  SmallVector<Token, 64> Toks = trialTokens(Before, Seq, Site, Depth);
  // Each trial starts from the error state of the session's start (the
  // errors of earlier trials would count toward the error limit).
  P.Diags.setErrorState(T.Errors);
  T.Diagnostics.Error = false;
  CutOffParse = nullptr;
  CutOffAtBoundary = false;
  PendingCutOff = true;
  InjectionContext Ctx;
  std::optional<SemaTokenInjection::LookupMarkScope> Mark;
  if (T.InstantiationSite && T.Place->isFunctionOrMethod()) {
    Ctx = InjectionContext(*T.InstantiationSite);
    if (T.InstantiationSite->LookupMark)
      Mark.emplace(S.TokenInjection(), T.InstantiationSite->LookupMark);
  }
  Ctx.Loc = Site.getBegin();
  Ctx.Context = T.Place;
  Ctx.Owner = cast<Decl>(T.Place);
  Ctx.InPlace = T.InPlace;
  Ctx.TemplateDepth = T.InPlace ? P.TemplateParameterDepth : 0;
  // In place, parsed in the context the tokens would be parsed in.
  std::optional<Sema::ContextRAII> InContext;
  if (T.InPlace && S.CurContext != T.Place)
    InContext.emplace(S, T.Place, /*NewThisContext=*/false);
  parseTrialTokens(T, Toks, Ctx, /*InKeptBody=*/InContext.has_value());
  bool Open = endTrial(T);
  return {!T.Diagnostics.Error, Open};
}

void TokenInjectionParser::EndWellFormedTrials() {
  Sema &S = P.Actions;
  std::unique_ptr<TrialSession> T = std::move(TrialSessions.back());
  TrialSessions.pop_back();
  S.CodeCompletion().CodeCompleter = T->SavedCompleter;
  CutOffParse = T->SavedCutOff;
  CutOffAtBoundary = T->SavedAtBoundary;
  CheckingWellFormed = T->SavedChecking;
  DiagnosticsEngine &Diags = P.Diags;
  if (T->PrevOwner)
    Diags.setClient(T->PrevOwner.release(), /*ShouldOwnClient=*/true);
  else
    Diags.setClient(T->PrevClient, /*ShouldOwnClient=*/false);
  Diags.setErrorState(T->Errors);
  for (const StoredDiagnostic &D : T->Diagnostics.Hard)
    Diags.Report(D);
}

bool TokenInjectionParser::parseArgumentsInPlace(
    ArrayRef<Token> Toks, SourceLocation Loc, unsigned Limit,
    SmallVectorImpl<Expr *> &Out, size_t &RestBegin) {
  RestBegin = Toks.size();
  InjectedParseScope IPS(*this, P.TemplateParameterDepth, Loc,
                         /*InPlace=*/true);
  IPS.enterTokens(Toks);
  // As Parser::ParseExpressionList, stopping after Limit arguments.
  while (!IPS.atEnd()) {
    ExprResult E = P.Tok.is(tok::l_brace) ? P.ParseBraceInitializer()
                                          : P.ParseAssignmentExpression();
    if (P.Tok.is(tok::ellipsis))
      E = P.Actions.ActOnPackExpansion(E.get(), P.ConsumeToken());
    if (E.isInvalid()) {
      IPS.setFailed();
      break;
    }
    Out.push_back(E.get());
    if (IPS.atEnd() || P.Tok.isNot(tok::comma))
      break;
    if (Out.size() == Limit) {
      // The comma before the arguments that are not looked at.
      SourceLocation Comma = P.Tok.getLocation();
      const Token *It = llvm::find_if(Toks, [&](const Token &T) {
        return T.is(tok::comma) && T.getLocation() == Comma;
      });
      if (It == Toks.end()) {
        IPS.setFailed();
        break;
      }
      RestBegin = It - Toks.begin();
      while (!IPS.atEnd())
        P.ConsumeAnyToken();
      break;
    }
    P.ConsumeToken(); // ','
  }
  return IPS.finishUnit(diag::err_ti_unexpected_injected_token);
}

void TokenInjectionParser::scanInPlace(ArrayRef<Token> Toks,
                                       SourceLocation Loc,
                                       llvm::function_ref<void()> Step) {
  InjectedParseScope IPS(*this, P.TemplateParameterDepth, Loc,
                         /*InPlace=*/true);
  IPS.enterTokens(Toks);
  while (!IPS.atEnd())
    Step();
  IPS.finishUnit(diag::err_ti_unexpected_injected_token);
}

bool TokenInjectionParser::parseInPlace(
    ArrayRef<Token> Toks, SourceLocation Loc, ExprResult *One,
    SmallVectorImpl<Expr *> *List, ArrayRef<ParsedRun> Runs,
    SmallVectorImpl<SourceLocation> *Starts) {
  InjectedParseScope IPS(*this, P.TemplateParameterDepth, Loc,
                         /*InPlace=*/true);
  IPS.enterTokens(Toks, Runs);
  if (List) {
    Parser::ExprVector Exprs;
    auto NoteStart = [&] {
      if (Starts)
        Starts->push_back(P.Tok.getLocation());
    };
    if (!IPS.atEnd() && P.ParseExpressionList(Exprs, NoteStart))
      IPS.setFailed();
    if (!IPS.finishUnit(diag::err_ti_unexpected_injected_token))
      return false;
    List->append(Exprs.begin(), Exprs.end());
    return true;
  }
  ExprResult E = P.ParseExpression();
  if (E.isInvalid())
    IPS.setFailed();
  bool Succeeded = IPS.finishUnit(diag::err_ti_tokens_after_injected_expression);
  *One = Succeeded ? E : ExprError();
  return Succeeded;
}

ExprResult TokenInjectionParser::parseOperatorExpansion(
    const FunctionDecl *Macro, SourceLocation OpLoc, ArrayRef<Token> Toks,
    ArrayRef<ParsedRun> Runs) {
  InjectedParseScope IPS(*this, P.TemplateParameterDepth, OpLoc,
                         /*InPlace=*/true);
  IPS.enterTokens(Toks, Runs);
  ExprResult E = parseOperatorResult(IPS, Macro, OpLoc);
  if (!IPS.finishUnit(diag::err_ti_tokens_after_injected_expression))
    E = ExprError();
  return E;
}

ExprResult TokenInjectionParser::parseOperatorResult(InjectedParseScope &IPS,
                                                     const FunctionDecl *Macro,
                                                     SourceLocation OpLoc) {
  ExprResult E = IPS.atEnd() ? ExprEmpty() : P.ParseExpression();
  // No tokens, or tokens after the expression: the parser has diagnosed
  // nothing yet.
  if (!E.isInvalid() && (!E.get() || !IPS.atEnd())) {
    P.Diag(OpLoc, diag::err_ti_operator_expansion_not_expression) << Macro;
    E = ExprError();
  }
  if (E.isInvalid())
    IPS.setFailed();
  IPS.skipRest();
  return E;
}

/// Adapted from llvm/llvm-project#208877 (Sirraide, head cbdaf27d8dd7),
/// clang/lib/Parse/Parser.cpp, Parser::TokenInjectionHandlerImpl::
/// ParseAsExpression: lexing and replacements copied; the parse runs in an
/// InjectedParseScope (isolated from the outer parse, including its token
/// cache) instead of saving only the current token.
ExprResult TokenInjectionParser::ParseAsExpression(
    StringRef Code, const llvm::StringMap<Token> &Replacements,
    SourceLocation InjectionLoc) {
  // Collect tokens. The lexer of the string must not feed a token cache of
  // the outer parse (a tentative parse).
  SmallVector<Token> Tokens;
  {
    Preprocessor::IsolatedTokenStreamRAII Isolation(P.PP);
    P.PP.LexTokensInString(Tokens, Code, InjectionLoc);
  }

  // The lexer should have added an EOF marker to the token list; the
  // injected parse adds its own.
  assert(!Tokens.empty() && Tokens.back().is(tok::eof));
  Tokens.pop_back();

  // Apply replacements.
  for (Token &T : Tokens) {
    if (T.is(tok::identifier)) {
      auto It = Replacements.find(T.getIdentifierInfo()->getName());
      if (It != Replacements.end())
        T = It->getValue();
    }
  }

  InjectionSite Site;
  Site.Context = P.Actions.CurContext;
  Site.Loc = InjectionLoc;
  InjectedParseScope IPS(*this, P.TemplateParameterDepth, InjectionLoc);
  IPS.enterSite(Site.Context, Site, /*LocalFrames=*/false);
  IPS.enterTokens(Tokens);
  ExprResult Res = P.ParseExpression();

  // We should have parsed exactly one expression.
  assert(IPS.atEnd() && "tokens after the injected expression");
  while (!IPS.atEnd())
    P.ConsumeAnyToken();
  return Res;
}
