//===--- ParseMacroCall.cpp - Raw-token macro calls in the token stream ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the macro-call splice sites of the token injection
// extension: a raw-token macro call name!(...) met where the parser chooses a
// production is replaced by its expansion in the token stream, and the parser
// goes on with the expansion's first token. GCC's model: the call is evaluated
// once, at the first parse that reaches it, and the expansion stays in the
// token stream whatever a tentative parse around it decides
// (recon/clang/spikes/spike-a-backtracking.md).
//
// Without a bracket after the '!' (T2-BRACKETLESS, GCC bracketless-basic.C,
// seq-var-*.C): name! whose name is a token sequence variable is replaced by
// the variable's value (with or without a bracket after it, which then
// stays); name! of a raw-token macro is name!(); any other name! is left to
// the parser. obj.name! is obj.name!().
//
// Expression macros (T2-OPER): the name decides (SemaTokenInjection::
// ActOnMacroCall); their arguments are parsed in place as an expression-list,
// and the expansion is parsed as one expression, which replaces the call as
// an annotation token. Their declarations, 'consteval name!(params) = impl;'
// and 'consteval operator@(params) = impl;', are rewritten at the start of
// the decl-specifier-seq (rewriteMacroDeclaration, GCC
// cp_parser_macro_declaration).
//
// Explicit template arguments (T2-TMPLNAME, GCC M8): name<args>!(...), also
// qualified and as obj.name<args>!(...), where the template argument list is
// found by counting brackets (GCC cp_macro_name_bang); an unqualified name
// that names a variable, a parameter, a data member or an enumerator makes
// a < b > !(c) a comparison, as a < b > (c) is. Sema decides what the call
// is (SemaTokenInjection::ActOnMacroCall).
//
//===----------------------------------------------------------------------===//

#include "clang/AST/SpliceSpecifier.h"
#include "clang/AST/TokenInjectionDump.h"
#include "clang/AST/TokenSequence.h"
#include "clang/AST/Attr.h"
#include "clang/AST/StmtTokenInjection.h"
#include "clang/Basic/DiagnosticParse.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Parse/TokenInjectionParser.h"
#include "clang/Sema/EffectJournal.h"
#include "llvm/ADT/ScopeExit.h"
#include "clang/Sema/EnterExpressionEvaluationContext.h"
#include "clang/Sema/DeclSpec.h"
#include "clang/Sema/ParsedTemplate.h"
#include "clang/Sema/SemaOpenEntity.h"
#include "clang/Sema/SemaTokenInjection.h"
#include "clang/AST/ConstevalProfiler.h"

using namespace clang;

void TokenInjectionParser::spliceTokens(Preprocessor::CurrentTokenMark Begin,
                                        ArrayRef<Token> Expansion) {
  // 3.10: the preprocessor does not see these tokens again.
  SmallVector<Token, 32> Expanded;
  if (llvm::any_of(Expansion, [](const Token &T) {
        return T.is(tok::identifier) && !T.isExpandDisabled() &&
               T.getIdentifierInfo()->isTIPlainMacro();
      })) {
    Expanded.assign(Expansion.begin(), Expansion.end());
    expandPlainMacrosIn(Expanded);
    Expansion = Expanded;
  }
  // For editors: completion in a literal whose tokens are read here
  // (spec 18).
  P.PP.recordTokenSequenceInjection(Begin.getLocation(), Expansion);
  P.PP.SpliceTokens(Begin, Expansion);
  // -fconsteval-profile: the tokens are parsed once the parser reads the
  // last one; until then, what the evaluation that injected them parses.
  if (ConstevalProfiler *Prof =
          ConstevalProfiler::get(P.getActions().getASTContext());
      Prof && !Expansion.empty()) {
    unsigned Parse = Prof->beginSplicedParse();
    P.PP.watchCachedToken(Expansion.back().getLocation(),
                          [Prof, Parse] { Prof->endSplicedParse(Parse); });
  }
  P.ConsumeAnyToken();
}

bool TokenInjectionParser::spliceTestMacroCall() {
  SourceLocation CallLoc = P.Tok.getLocation();
  Preprocessor::CurrentTokenMark Begin = P.PP.markCurrentToken(P.Tok);
  P.ConsumeToken(); // name
  P.ConsumeToken(); // '!'
  P.ConsumeParen();
  CachedTokens Args;
  if (!P.ConsumeAndStoreUntil(tok::r_paren, Args, /*StopAtSemi=*/false,
                              /*ConsumeFinalToken=*/false)) {
    // At the end of the file: nothing to splice.
    P.Diag(P.Tok, diag::err_expected) << tok::r_paren;
    return true;
  }
  if (!EvaluatedTestCalls.insert(CallLoc).second)
    P.Diag(CallLoc, diag::err_ti_test_hook_failed)
        << "the macro call is evaluated a second time";
  spliceTokens(Begin, Args);
  return true;
}

bool TokenInjectionParser::spliceStressRun() {
  // The runs start with a name (a splice macro call is no run).
  if (P.Tok.isOneOf(tok::l_splice, tok::annot_splice))
    return false;
  if (P.Tok.is(tok::annot_cxxscope) && P.NextToken().isNot(tok::identifier))
    return false;
  if (!StressedRuns.insert(P.Tok.getLocation()).second)
    return false;
  Preprocessor::CurrentTokenMark Begin = P.PP.markCurrentToken(P.Tok);
  SmallVector<Token, 4> Run{P.Tok};
  if (P.Tok.is(tok::annot_cxxscope)) {
    P.ConsumeAnnotationToken();
    Run.push_back(P.Tok);
  }
  while (P.NextToken().isOneOf(tok::coloncolon, tok::period, tok::arrow) &&
         P.GetLookAheadToken(2).is(tok::identifier)) {
    P.ConsumeToken();
    Run.push_back(P.Tok);
    P.ConsumeToken();
    Run.push_back(P.Tok);
  }
  spliceTokens(Begin, Run);
  return true;
}


/// The closing bracket of the opening bracket \p K, or tok::unknown.
static tok::TokenKind closerOf(tok::TokenKind K) {
  switch (K) {
  case tok::l_paren:
    return tok::r_paren;
  case tok::l_square:
    return tok::r_square;
  case tok::l_brace:
    return tok::r_brace;
  default:
    return tok::unknown;
  }
}

/// The number of macro-call expansions and injections \p Loc is in (spec:
/// nesting of macro expansion and injection, -fexpansion-depth).
static unsigned expansionDepth(const SourceManager &SM, SourceLocation Loc) {
  unsigned Depth = 0;
  for (; Loc.isMacroID(); Loc = SM.getImmediateMacroCallerLoc(Loc)) {
    if (SM.isMacroArgExpansion(Loc))
      continue;
    SrcMgr::ExpansionKind K =
        SM.getSLocEntry(SM.getFileID(Loc)).getExpansion().getKind();
    if (K == SrcMgr::ExpansionKind::MacroCall ||
        K == SrcMgr::ExpansionKind::Injection)
      ++Depth;
  }
  return Depth;
}

/// The token \p I tokens after the parser's current token (0: the current
/// token).
static const Token &peekToken(Parser &P, unsigned I) {
  return I == 0 ? P.getCurToken() : P.GetLookAheadToken(I);
}

namespace {
/// Where the parts of a macro call name are (macroCallName()), as token
/// indexes after the parser's current token.
struct MacroCallShape {
  /// The identifier or the template-id annotation.
  unsigned Name;
  /// The '!'.
  unsigned Bang;
  /// name<args>! (or an annotated template-id).
  bool TemplateArgs;
};
} // namespace

/// Whether the tokens from the \p I-th one on are the name of a macro call,
/// [::] (identifier ::)* name ! bracket, the qualifier possibly annotated
/// already, the bracket optional if \p Bracketless. The name is an
/// identifier, possibly followed by a template argument list '<' ... '>'
/// found by counting brackets (GCC cp_macro_name_bang), or a template-id
/// annotated already. (No other construct has an identifier followed by '!';
/// '!=' is one token.) If \p CheckTemplate, the name is the first token and
/// has a template argument list, it is not a call if it names a variable (a
/// < b > !(c) is a comparison; SemaTokenInjection::canBeMacroTemplateName).
static std::optional<MacroCallShape> macroCallName(Parser &P, unsigned I,
                                                   bool Bracketless = false,
                                                   bool CheckTemplate = false,
                                                   bool RequireBang = true) {
  unsigned First = I;
  if (peekToken(P, I).isOneOf(tok::annot_cxxscope, tok::coloncolon))
    ++I;
  while (peekToken(P, I).is(tok::identifier) &&
         peekToken(P, I + 1).is(tok::coloncolon))
    I += 2;
  MacroCallShape Shape{I, I + 1, false};
  const Token &Name = peekToken(P, I);
  if (Name.is(tok::annot_template_id)) {
    // Not an operator-function-id or a literal-operator-id.
    if (!static_cast<TemplateIdAnnotation *>(Name.getAnnotationValue())->Name)
      return std::nullopt;
    Shape.TemplateArgs = true;
  } else if (Name.isNot(tok::identifier)) {
    return std::nullopt;
  } else if (peekToken(P, Shape.Bang).is(tok::less)) {
    Shape.TemplateArgs = true;
    int Angles = 0;
    unsigned Depth = 0;
    for (;; ++Shape.Bang) {
      switch (peekToken(P, Shape.Bang).getKind()) {
      case tok::less:
        Angles += !Depth;
        break;
      case tok::greater:
        Angles -= !Depth;
        break;
      case tok::greatergreater:
        Angles -= Depth ? 0 : 2;
        break;
      case tok::l_paren:
      case tok::l_square:
      case tok::l_brace:
        ++Depth;
        break;
      case tok::r_paren:
      case tok::r_square:
      case tok::r_brace:
        if (Depth-- == 0)
          return std::nullopt;
        break;
      case tok::semi:
      case tok::eof:
        return std::nullopt;
      default:
        break;
      }
      if (Angles <= 0)
        break;
    }
    if (Angles < 0)
      return std::nullopt;
    ++Shape.Bang;
  }
  if (!RequireBang)
    return Shape;
  if (!peekToken(P, Shape.Bang).is(tok::exclaim) ||
      (!Bracketless &&
       closerOf(peekToken(P, Shape.Bang + 1).getKind()) == tok::unknown))
    return std::nullopt;
  if (CheckTemplate && I == First && Shape.TemplateArgs &&
      Name.is(tok::identifier) &&
      !P.getActions().TokenInjection().canBeMacroTemplateName(
          P.getCurScope(), Name.getIdentifierInfo(), Name.getLocation()))
    return std::nullopt;
  return Shape;
}

//===----------------------------------------------------------------------===//
// One macro call
//===----------------------------------------------------------------------===//

/// The parser of one raw-token macro call, plain (name!(...)) or with a
/// receiver (obj.name!(...)), or of a token sequence variable name!: its name
/// and arguments, its evaluation, and the splice of its expansion over the
/// call and what precedes it from a mark.
class TokenInjectionParser::MacroCallParser {
public:
  explicit MacroCallParser(TokenInjectionParser &TIP) : TIP(TIP), P(TIP.P) {}

  /// The call after an '@' with its '!' left out (spec 13.3): the bracket,
  /// if any, follows the name directly.
  void setImplicitBang() { ImplicitBang = true; }

  /// What the name of the plain call [qualifier] name! that starts at the
  /// current token denotes (SemaTokenInjection::classifyMacroName); the
  /// qualifier, if any, is an annotation already. Nothing is consumed.
  SemaTokenInjection::MacroNameKind classifyName();

  /// Parses the call from its name: [qualifier] name ! bracket arguments,
  /// or [qualifier] name ! without a bracket after it (a call without
  /// arguments). The qualifier, if any, is an annotation already. The
  /// current token becomes the last token of the call: the closing bracket
  /// (or the end of the file), or the '!' of a call without a bracket.
  void parseFromName() {
    parseName();
    parseArguments();
  }

  /// A receiver call: the current token is the '.' or '->' after the
  /// receiver, which starts with the token at \p Start, and \p Object is
  /// the parsed receiver. Parses the call; if the receiver is valid,
  /// evaluates it into \p Exp (no tokens if it is erroneous) and returns
  /// true. An invalid receiver makes the call erroneous without evaluating
  /// it: the call is consumed and the result is false (one diagnostic, the
  /// receiver's; GCC reports the receiver twice, KNOWN_ISSUES 64).
  bool parseReceiverCall(SourceLocation Start, ExprResult Object,
                         SemaTokenInjection::MacroExpansion &Exp);

  /// Evaluates the parsed call through SemaTokenInjection::ActOnMacroCall;
  /// no tokens if it is erroneous.
  SemaTokenInjection::MacroExpansion
  evaluate(const SemaTokenInjection::MacroReceiver *Receiver);

  /// Spec 3.7: the call forms part of a template declaration (outside of a
  /// function body, a class body and an expression): the macro is chosen at
  /// the definition, an argument that depends on a template parameter being
  /// plain tokens, which only '...' accepts.
  bool DeclarationPart = false;
  void setDeclarationPart(MacroCallSite Site) {
    DeclarationPart =
        P.TemplateParameterDepth > 0 &&
        (!P.Actions.CurContext->isDependentContext() ||
         TIP.InBaseSpecifier) &&
        !P.Actions.TokenInjection().isParsingTemplateCode() &&
        (Site == MacroCallSite::Declaration ||
         Site == MacroCallSite::MemberDeclaration ||
         Site == MacroCallSite::DeclSpecifier ||
         Site == MacroCallSite::DeclSpecifierScan);
  }

  /// Replaces the tokens from \p Begin through the call by the expansion
  /// \p Exp, or by what an erroneous call (no tokens) leaves at \p Site.
  void splice(Preprocessor::CurrentTokenMark Begin, MacroCallSite Site,
              const SemaTokenInjection::MacroExpansion &Exp);

  /// The receiver call at the start of a statement or declaration (GCC M7,
  /// cp_parser_receiver_macro_in_place): finds the candidate '.' or '->'
  /// from the current token into \p SC (false if there is none).
  static bool findStatementCall(TokenInjectionParser &TIP, StatementCall &SC);

  /// Parses the expression that starts at the current token, stopping at
  /// the call \p SC if the postfix-expression that starts there reaches it.
  static ExprResult parseUpToStatementCall(TokenInjectionParser &TIP,
                                           StatementCall &SC);

  /// A receiver call at the start of a declaration, member-declaration or
  /// type-specifier-seq (spliceMacroCall()).
  static bool spliceLeadingReceiverCall(TokenInjectionParser &TIP,
                                        MacroCallSite Site);

private:
  /// [qualifier] name [template-argument-list]; the current token becomes
  /// the '!'.
  void parseName();

  /// From the '!' after the name: the bracketed arguments, or nothing if no
  /// bracket follows (parseFromName()).
  void parseArguments();

  /// Whether the call is nested too deep in expansions (diagnosed).
  bool tooDeep();

  /// The macro as written, for diagnostics: the name, or the splice.
  std::string diagName() const;

  /// The parsed call depends on a template parameter (\p IsExpression: an
  /// expression macro was found): the expression that waits for the
  /// instantiation as the call's tokens, or an error (diagnosed).
  ExprResult waitingCall(MacroCallSite Site, bool IsExpression);

  TokenInjectionParser &TIP;
  Parser &P;
  CXXScopeSpec SS;
  IdentifierInfo *Name = nullptr;
  SourceLocation NameLoc;
  /// The first token of the call after the receiver: the qualifier or the
  /// name.
  SourceLocation CallStart;
  /// The explicit template arguments of name<args>! (T2-TMPLNAME).
  bool HasTemplateArgs = false;
  bool TemplateArgsInvalid = false;
  TemplateArgumentListInfo TemplateArgs;
  SmallVector<Token, 32> Args;
  SourceRange CallRange;
  bool Balanced = true;
  /// An unterminated argument takes the rest of the file, as in GCC; the
  /// call is then erroneous like any other.
  bool Unterminated = false;
  /// name! without a bracket after it: no arguments.
  bool Bracketless = false;
  /// See setImplicitBang().
  bool ImplicitBang = false;
  /// The current token after the call is not part of it: it follows the
  /// expansion (a call after '@' without '!' and without a bracket).
  bool KeepCurrent = false;
  /// With KeepCurrent: queue_resume_at removed the current token too (2.9).
  bool DropCurrent = false;
  /// The receiver of a receiver call as written, and the '.' or '->' after
  /// it with the 'template' that may follow.
  SmallVector<Token, 16> ReceiverTokens;
  SmallVector<Token, 2> ReceiverOps;
  /// The parse cache: the receiver and the arguments of an expression macro
  /// as parsed before the macro runs.
  ParsedPieces Pieces;
  /// The receiver and the arguments of an expression macro as parsed: the
  /// operands of a call that waits (InjectedTokensExpr).
  SmallVector<Expr *, 4> Operands;
  /// Whether the arguments have been parsed (an expression macro).
  bool ArgsParsed = false;
};

/// The receiver call that onExpressionStatement() (or a declaration site)
/// has chosen: the first token of the statement and the '.' or '->' of the
/// call; once the postfix-expression that starts the statement has reached
/// the call, its parsed receiver and the mark of its start.
struct TokenInjectionParser::StatementCall {
  SourceLocation Start;
  SourceLocation Dot;
  bool Stopped = false;
  ExprResult Object;
  Preprocessor::CurrentTokenMark Mark;
};

SemaTokenInjection::MacroNameKind
TokenInjectionParser::MacroCallParser::classifyName() {
  CXXScopeSpec Qual;
  Token NameTok = P.Tok;
  if (P.Tok.is(tok::annot_cxxscope)) {
    P.Actions.RestoreNestedNameSpecifierAnnotation(
        P.Tok.getAnnotationValue(), P.Tok.getAnnotationRange(), Qual);
    NameTok = P.NextToken();
  }
  return P.Actions.TokenInjection().classifyMacroName(
      P.getCurScope(), Qual, NameTok.getIdentifierInfo(),
      NameTok.getLocation());
}

void TokenInjectionParser::MacroCallParser::parseName() {
  CallStart = P.Tok.getLocation();
  if (P.Tok.is(tok::annot_cxxscope)) {
    P.Actions.RestoreNestedNameSpecifierAnnotation(
        P.Tok.getAnnotationValue(), P.Tok.getAnnotationRange(), SS);
    P.ConsumeAnnotationToken();
  }
  // A template-id that a parse of the qualifier (or an earlier tentative
  // parse) has annotated.
  if (P.Tok.is(tok::annot_template_id)) {
    TemplateIdAnnotation *TemplateId = P.takeTemplateIdAnnotation(P.Tok);
    Name = const_cast<IdentifierInfo *>(TemplateId->Name);
    NameLoc = TemplateId->TemplateNameLoc;
    HasTemplateArgs = true;
    TemplateArgsInvalid = TemplateId->isInvalid();
    TemplateArgs.setLAngleLoc(TemplateId->LAngleLoc);
    TemplateArgs.setRAngleLoc(TemplateId->RAngleLoc);
    ASTTemplateArgsPtr Parsed(TemplateId->getTemplateArgs(),
                              TemplateId->NumArgs);
    P.Actions.translateTemplateArguments(Parsed, TemplateArgs);
    P.ConsumeAnnotationToken();
    return;
  }
  // The '!' after a template argument list, where an erroneous one resumes.
  SourceLocation BangLoc;
  if (P.NextToken().is(tok::less)) {
    std::optional<MacroCallShape> Shape =
        macroCallName(P, 0, /*Bracketless=*/true, /*CheckTemplate=*/false,
                      /*RequireBang=*/!ImplicitBang);
    assert(Shape && Shape->TemplateArgs && "not at name<args>!");
    BangLoc = peekToken(P, Shape->Bang).getLocation();
  }
  Name = P.Tok.getIdentifierInfo();
  NameLoc = P.ConsumeToken();
  if (P.Tok.isNot(tok::less))
    return;
  HasTemplateArgs = true;
  SourceLocation LAngleLoc, RAngleLoc;
  Parser::TemplateArgList Parsed;
  if (P.ParseTemplateIdAfterTemplateName(/*ConsumeLastToken=*/true, LAngleLoc,
                                         Parsed, RAngleLoc)) {
    TemplateArgsInvalid = true;
    while (P.Tok.isNot(tok::eof) && P.Tok.getLocation() != BangLoc)
      P.ConsumeAnyToken();
    return;
  }
  TemplateArgs.setLAngleLoc(LAngleLoc);
  TemplateArgs.setRAngleLoc(RAngleLoc);
  ASTTemplateArgsPtr Args(Parsed);
  P.Actions.translateTemplateArguments(Args, TemplateArgs);
}

void TokenInjectionParser::MacroCallParser::parseArguments() {
  if (ImplicitBang) {
    // '[[' begins an attribute-specifier, not the arguments.
    if (!(P.Tok.isOneOf(tok::l_paren, tok::l_brace) ||
          (P.Tok.is(tok::l_square) && P.NextToken().isNot(tok::l_square)))) {
      Bracketless = true;
      KeepCurrent = true;
      CallRange = SourceRange(NameLoc, P.PrevTokLocation);
      return;
    }
    Balanced = TIP.parseMacroArguments(Args, Unterminated);
    CallRange = SourceRange(NameLoc, Unterminated ? P.PrevTokLocation
                                                  : P.Tok.getLocation());
    return;
  }
  // name! without a bracket after it is name!() (GCC); the '!' is the last
  // token of the call.
  if (closerOf(P.NextToken().getKind()) == tok::unknown) {
    Bracketless = true;
    CallRange = SourceRange(NameLoc, P.Tok.getLocation());
    return;
  }
  P.ConsumeToken(); // '!'
  Balanced = TIP.parseMacroArguments(Args, Unterminated);
  // The current token is the closing bracket, or the end of the file.
  CallRange = SourceRange(NameLoc, Unterminated ? P.PrevTokLocation
                                                : P.Tok.getLocation());
}

bool TokenInjectionParser::parseMacroArguments(SmallVectorImpl<Token> &Args,
                                               bool &Unterminated) {
  // The arguments: every token up to the matching closing bracket; (), []
  // and {} must balance, whatever bracket opened the argument.
  bool Balanced = true;
  Unterminated = false;
  SourceLocation OpenLoc = P.Tok.getLocation();
  SmallVector<tok::TokenKind, 16> Closers{closerOf(P.Tok.getKind())};
  assert(Closers.back() != tok::unknown && "at an opening bracket");
  P.ConsumeAnyToken();
  // The location of the last entity token given back (below).
  SourceLocation EntityLoc;
  while (true) {
    if (P.Tok.is(tok::code_completion)) {
      // Code completion in the arguments (the lexer stops there): they are
      // parsed as expressions where the call is, so that completion and
      // signature help see the code as written. The macro's own parameters
      // offer no signature help.
      Args.push_back(P.Tok);
      SmallVector<Expr *, 4> Ignored;
      parseInPlace(Args, OpenLoc, /*One=*/nullptr, &Ignored, /*Runs=*/{});
      P.cutOffParsing();
      Unterminated = true;
      return false;
    }
    if (P.Tok.is(tok::eof)) {
      P.Diag(OpenLoc, diag::err_ti_macro_unterminated);
      Unterminated = true;
      break;
    }
    tok::TokenKind K = P.Tok.getKind();
    if (tok::TokenKind C = closerOf(K); C != tok::unknown) {
      Closers.push_back(C);
    } else if (K == tok::r_paren || K == tok::r_square || K == tok::r_brace) {
      if (K != Closers.back()) {
        if (Balanced)
          P.Diag(P.Tok, diag::err_ti_macro_mismatched_bracket)
              << tok::getPunctuatorSpelling(K);
        Balanced = false;
        // A bracket that closes an outer one ends the inner ones; any other
        // is skipped.
        if (llvm::is_contained(Closers, K)) {
          while (Closers.back() != K)
            Closers.pop_back();
        }
      }
      if (Closers.back() == K) {
        Closers.pop_back();
        if (Closers.empty())
          break;
      }
    }
    // A token of the parse cache: the tokens it stands for (GCC).
    if (P.Tok.is(tok::annot_ti_parsed_operand)) {
      ArrayRef<Token> Toks = getParsedOperandTokens(P.Tok);
      Args.append(Toks.begin(), Toks.end());
    } else if (const Token *Entity = findInjectedEntityToken(P.Tok)) {
      // An entity token of injected tokens was materialized as the splice
      // '[: r :]' (or a type name) for the parser, with every token at its
      // location; the macro receives the entity token, one token (GCC).
      if (EntityLoc != Entity->getLocation())
        Args.push_back(*Entity);
      EntityLoc = Entity->getLocation();
    } else {
      Args.push_back(P.Tok);
    }
    P.ConsumeAnyToken();
  }
  return Balanced;
}

const Token *
TokenInjectionParser::findInjectedEntityToken(const Token &Tok) const {
  SourceLocation L = Tok.getLocation();
  if (L.isInvalid())
    return nullptr;
  auto Find = [&](SourceLocation L) -> const Token * {
    auto It = InjectedTokenIndex.find(L.getRawEncoding());
    if (It == InjectedTokenIndex.end() || It->second.empty())
      return nullptr;
    const auto &[Entry, Index] = It->second.back();
    const Token &Logged = InjectedLog[Entry].Tokens[Index];
    return TokenSequence::isEntityToken(Logged) && !Logged.isSpliceOperand()
               ? &Logged
               : nullptr;
  };
  if (const Token *Entity = Find(L))
    return Entity;
  // The '[:', ':]' and keyword that materializeBoundTokens adds are spelled
  // in scratch space, expanded at the entity token's location.
  if (L.isMacroID())
    return Find(P.PP.getSourceManager().getImmediateExpansionRange(L).getBegin());
  return nullptr;
}

bool TokenInjectionParser::MacroCallParser::tooDeep() {
  unsigned Max = P.getLangOpts().ExpansionDepth;
  if (!Max || expansionDepth(P.PP.getSourceManager(), NameLoc) < Max)
    return false;
  P.Diag(NameLoc, diag::err_ti_expansion_depth) << Max;
  return true;
}

std::string TokenInjectionParser::MacroCallParser::diagName() const {
  return ("'" + Name->getName() + "!'").str();
}

ExprResult
TokenInjectionParser::MacroCallParser::waitingCall(MacroCallSite Site,
                                                   bool IsExpression) {
  // GCC round 3, rule R1: outside of a deferred region, such a call waits as
  // one expression. It is kept as its tokens as written (an annotated
  // qualifier or splice stands for the pattern's names), parsed again at
  // the instantiation with the names visible here (InjectedTokensExpr).
  // A receiver call keeps its receiver as written and the '.' or '->' in
  // front of the call (the whole postfix-expression is replaced). Not
  // where no expression can stand.
  // Spec 3.7: in a template but neither in a function body nor in a class
  // body, a call that cannot be expanded at the definition waits only at an
  // expression position; one that forms part of the declaration itself is
  // an error.
  if (P.TemplateParameterDepth > 0 &&
      (!P.Actions.CurContext->isDependentContext() || TIP.InBaseSpecifier) &&
      !P.Actions.TokenInjection().isParsingTemplateCode() &&
      (Site == MacroCallSite::Declaration ||
       Site == MacroCallSite::MemberDeclaration ||
       Site == MacroCallSite::DeclSpecifier ||
       Site == MacroCallSite::DeclSpecifierScan)) {
    P.Diag(NameLoc, diag::err_ti_macro_expr_dependent)
        << diagName() << !IsExpression;
    return ExprError();
  }
  SmallVector<Token, 32> Toks(ReceiverTokens.begin(), ReceiverTokens.end());
  Toks.append(ReceiverOps.begin(), ReceiverOps.end());
  size_t Kept = Toks.size();
  if (!Unterminated && Site != MacroCallSite::Declaration &&
      Site != MacroCallSite::MemberDeclaration &&
      TIP.getReceiverTokens(CallStart, P.NextToken().getLocation(), Toks) &&
      Toks.size() != Kept &&
      Toks.back().getLocation() == P.Tok.getLocation()) {
    SourceLocation Start = Toks.front().getLocation();
    InjectionSite At = P.Actions.TokenInjection().captureWaitingSite(
        P.getCurScope(), P.Actions.CurContext, P.TemplateParameterDepth,
        Start);
    // The call as written, for its mangling (a spliced macro is not
    // described).
    InjectedTokensCall Call;
    Call.Name = Name;
    Call.Qualifier = SS.getScopeRep();
    Call.HasReceiver = !ReceiverOps.empty();
    Call.IsArrow = Call.HasReceiver && ReceiverOps.front().is(tok::arrow);
    if (HasTemplateArgs)
      Call.TemplateArgs =
          ASTTemplateArgumentListInfo::Create(P.Actions.Context, TemplateArgs);
    if (!ArgsParsed)
      Call.RawArgs = TokenSequence::create(P.Actions.Context, Args);
    return P.Actions.TokenInjection().BuildInjectedTokensExpr(
        At, TokenSequence::create(P.Actions.Context, Toks),
        SourceRange(Start, P.Tok.getLocation()), Operands, Call);
  }

  P.Diag(NameLoc, diag::err_ti_macro_expr_dependent)
      << diagName() << !IsExpression;
  return ExprError();
}

SemaTokenInjection::MacroExpansion
TokenInjectionParser::MacroCallParser::evaluate(
    const SemaTokenInjection::MacroReceiver *Receiver) {
  // An invalid qualifier or template argument list has been diagnosed.
  if (!Balanced || Unterminated || SS.isInvalid() || TemplateArgsInvalid ||
      tooDeep())
    return {};
  // 3.4: the arguments, split at the commas outside of brackets, are parsed
  // as expressions only to find their types, without diagnostics; one that
  // is no expression is an invalid argument of type void, which only '...'
  // accepts. (The whole is tried first as an expression-list, so that a
  // comma in a template argument list stays inside its argument.)
  auto ParseArguments = [&](SmallVectorImpl<Expr *> &Out) {
    if (Args.empty())
      return true;
    // Only the types matter: an unevaluated operand, analysed tentatively
    // (no diagnostics, no typo correction). The expressions are not reused
    // for the expansion, which is parsed where it is put.
    Sema::TentativeAnalysisScope Tentative(P.Actions);
    EnterExpressionEvaluationContext Unevaluated(
        P.Actions, Sema::ExpressionEvaluationContext::Unevaluated);
    DiagnosticsEngine &Diags = P.PP.getDiagnostics();
    bool Suppressed = Diags.getSuppressAllDiagnostics();
    Diags.setSuppressAllDiagnostics(true);
    llvm::scope_exit Restore(
        [&] { Diags.setSuppressAllDiagnostics(Suppressed); });
    auto Clean = [](ArrayRef<Expr *> Es) {
      return llvm::none_of(Es, [](const Expr *E) {
        return !E || E->containsErrors();
      });
    };
    // An argument that depends on a template parameter, where the call
    // forms part of a template declaration: plain tokens.
    auto Known = [&](Expr *E) -> Expr * {
      if (!DeclarationPart || !E->isInstantiationDependent())
        return E;
      return new (P.Actions.Context) OpaqueValueExpr(
          E->getBeginLoc(), P.Actions.Context.VoidTy, VK_PRValue);
    };
    SmallVector<Expr *, 4> Whole;
    if (TIP.parseInPlace(Args, NameLoc, /*One=*/nullptr, &Whole, /*Runs=*/{}) &&
        Clean(Whole)) {
      for (Expr *&E : Whole)
        E = Known(E);
      Out.append(Whole.begin(), Whole.end());
      Operands.append(Whole.begin(), Whole.end());
      ArgsParsed = true;
      return true;
    }
    // Piece by piece.
    ASTContext &Ctx = P.Actions.Context;
    unsigned Begin = 0, Depth = 0;
    for (unsigned I = 0, N = Args.size(); I <= N; ++I) {
      if (I != N) {
        const Token &T = Args[I];
        if (T.isOneOf(tok::l_paren, tok::l_square, tok::l_brace))
          ++Depth;
        else if (T.isOneOf(tok::r_paren, tok::r_square, tok::r_brace))
          Depth -= Depth != 0;
        if (Depth || T.isNot(tok::comma))
          continue;
      }
      ArrayRef<Token> Piece = ArrayRef<Token>(Args).slice(Begin, I - Begin);
      SourceLocation Loc =
          Piece.empty() ? (I != N ? Args[I].getLocation() : NameLoc)
                        : Piece.front().getLocation();
      SmallVector<Expr *, 1> One;
      Expr *E = nullptr;
      if (!Piece.empty() &&
          TIP.parseInPlace(Piece, NameLoc, /*One=*/nullptr, &One,
                           /*Runs=*/{}) &&
          One.size() == 1 && Clean(One))
        E = Known(One.front());
      else
        E = new (Ctx) OpaqueValueExpr(Loc, Ctx.VoidTy, VK_PRValue);
      Out.push_back(E);
      Operands.push_back(E);
      Begin = I + 1;
    }
    ArgsParsed = true;
    return true;
  };
  // 2.9: the tokens after the call are its input; what queue_resume_at
  // removes is not read again.
  TIP.beginInput(KeepCurrent ? InputMode::AtCurrent : InputMode::AfterCurrent);
  SemaTokenInjection::MacroExpansion Exp =
      P.Actions.TokenInjection().ActOnMacroCall(
          P.getCurScope(), SS, Name, NameLoc,
          HasTemplateArgs ? &TemplateArgs : nullptr, Receiver, Args,
          Bracketless, CallRange, ParseArguments);
  auto [Skip, Input] = TIP.endInput(Exp.Block);
  // The current token is the first of the input after a call without
  // brackets: the splice leaves it out.
  if (Skip && KeepCurrent) {
    DropCurrent = true;
    P.PP.eraseUnreadCachedTokens(Skip - 1);
  } else if (Skip) {
    P.PP.eraseUnreadCachedTokens(Skip);
  }
  TIP.expandPeekedPlainMacros(Input, Skip);
  return Exp;
}

bool TokenInjectionParser::MacroCallParser::parseReceiverCall(
    SourceLocation Start, ExprResult Object,
    SemaTokenInjection::MacroExpansion &Exp) {
  Exp = {};
  bool IsArrow = P.Tok.is(tok::arrow);
  bool HaveTokens =
      TIP.getReceiverTokens(Start, P.Tok.getLocation(), ReceiverTokens);
  ReceiverOps.push_back(P.Tok);
  P.ConsumeToken(); // '.' or '->'
  // GCC skips 'template' (obj.template name!(...) is obj.name!(...)).
  if (P.Tok.is(tok::kw_template)) {
    ReceiverOps.push_back(P.Tok);
    P.ConsumeToken();
  }
  // A qualifier is looked up as written, not in the class of the object.
  auto AtName = [&] {
    return P.Tok.isOneOf(tok::annot_template_id, tok::l_splice,
                         tok::annot_splice) ||
           (P.Tok.is(tok::identifier) && P.NextToken().isNot(tok::coloncolon));
  };
  if (!AtName()) {
    if (P.Tok.isNot(tok::annot_cxxscope))
      P.TryAnnotateCXXScopeToken();
    // An erroneous qualifier that was not annotated: skip it.
    while (P.Tok.isOneOf(tok::coloncolon, tok::annot_cxxscope,
                         tok::identifier) &&
           !AtName() &&
           !(P.Tok.is(tok::annot_cxxscope) &&
             P.NextToken().isOneOf(tok::identifier, tok::annot_template_id))) {
      SS.SetInvalid(P.Tok.getLocation());
      P.ConsumeAnyToken();
    }
  }
  parseFromName();
  if (!Object.isUsable() || Object.get()->containsErrors()) {
    // The receiver has been diagnosed; the call is consumed unevaluated.
    if (!Unterminated)
      P.ConsumeAnyToken();
    return false;
  }
  if (!HaveTokens) {
    P.Diag(NameLoc, diag::err_ti_macro_receiver_unavailable) << diagName();
    return true;
  }
  SemaTokenInjection::MacroReceiver Receiver;
  Receiver.Tokens = ReceiverTokens;
  Receiver.IsArrow = IsArrow;
  Receiver.Object = Object.get();
  Operands.push_back(Object.get());
  noteParsedPiece(Pieces, ReceiverTokens, Object.get());
  Exp = evaluate(&Receiver);
  return true;
}

void TokenInjectionParser::MacroCallParser::splice(
    Preprocessor::CurrentTokenMark Begin, MacroCallSite Site,
    const SemaTokenInjection::MacroExpansion &Exp) {
  SmallVector<Token, 32> Expansion;
  // A call that waits for the instantiation stands where it is written as
  // one expression, like an erroneous one.
  ExprResult Value = ExprError();
  if (Exp.Dependent && (Site == MacroCallSite::Declaration ||
                        Site == MacroCallSite::MemberDeclaration)) {
    // Where declarations stand, the call waits for the instantiation as a
    // consteval block that injects the call as written: it is expanded
    // there, in place, with the names of the template (3.7).
    SmallVector<Token, 32> Call;
    if (!Unterminated &&
        TIP.getWrittenTokens(CallRange.getBegin(), CallRange.getEnd(), Call) &&
        !Call.empty()) {
      ExprResult Queue =
          P.Actions.TokenInjection().BuildWaitingInjection(
              NameLoc, CallRange, Call);
      if (Queue.isUsable()) {
        auto Make = [&](tok::TokenKind K, const char *Ident = nullptr) {
          Token T;
          T.startToken();
          T.setKind(K);
          T.setLocation(NameLoc);
          if (Ident)
            T.setIdentifierInfo(P.PP.getIdentifierInfo(Ident));
          return T;
        };
        Token QueueTok = Make(tok::annot_primary_expr);
        QueueTok.setAnnotationEndLoc(CallRange.getEnd());
        Parser::setExprAnnotation(QueueTok, Queue);
        SmallVector<Token, 8> Block = {Make(tok::kw_consteval, "consteval"),
                                       Make(tok::l_brace), QueueTok,
                                       Make(tok::semi), Make(tok::r_brace)};
        if (KeepCurrent && !DropCurrent)
          Block.push_back(P.Tok);
        TIP.spliceTokens(Begin, Block);
        return;
      }
    }
  }
  if (Exp.Dependent)
    Value = waitingCall(Site, Exp.IsExpression);
  if (const TokenSequence *Seq = Exp.Tokens) {
    // 3.1: what the implementation queued itself comes first.
    if (Exp.Block) {
      sema::EffectJournal &J =
          P.Actions.TokenInjection().getEffectJournal();
      for (const sema::PendingInjection &E :
           J.takePendingInjections(Exp.Block)) {
        SmallVector<Token, 32> Toks;
        if (TIP.beginInjection(E.Target, E.Seq, E.Site, Toks))
          Expansion.append(Toks.begin(), Toks.end());
      }
    }
    size_t Queued = Expansion.size();
    Expansion.append(Seq->tokens().begin(), Seq->tokens().end());
    SmallVector<ParsedRun, 4> Runs;
    findParsedRuns(Expansion, Queued, Pieces, Runs);
    P.PP.relocateInjectedTokens(
        MutableArrayRef<Token>(Expansion).drop_front(Queued), CallRange,
        SrcMgr::ExpansionKind::MacroCall);
    TIP.prepareInjectedTokens(Expansion, Runs);
    // The stream goes on after the last replaced token (receiver tokens).
    if (TIP.ReceiverSitesActive && !TIP.InjectedLog.empty())
      TIP.InjectedLog.back().ReplacedEnd = P.Tok.getLocation();
  } else if (Site != MacroCallSite::Declaration &&
             Site != MacroCallSite::MemberDeclaration) {
    // Where an expression can stand, an erroneous call is an invalid one, so
    // that the error does not cascade.
    Token Placeholder;
    Placeholder.startToken();
    Placeholder.setKind(tok::annot_primary_expr);
    Placeholder.setLocation(NameLoc);
    Placeholder.setAnnotationEndLoc(CallRange.getEnd());
    Parser::setExprAnnotation(Placeholder, Value);

    Expansion.push_back(Placeholder);
  }
  // The end of the file is not part of the call: it follows the expansion.
  if (Unterminated || (KeepCurrent && !DropCurrent))
    Expansion.push_back(P.Tok);
  TIP.spliceTokens(Begin, Expansion);
}

bool TokenInjectionParser::spliceRawMacroCall(MacroCallSite Site) {
  // The shape [::] (identifier ::)* name ! [bracket], the qualifier possibly
  // annotated already, the name possibly with template arguments. The common
  // case costs one lookahead.
  if (P.Tok.is(tok::identifier) &&
      !P.NextToken().isOneOf(tok::exclaim, tok::coloncolon, tok::less))
    return false;
  std::optional<MacroCallShape> Shape =
      macroCallName(P, 0, /*Bracketless=*/true, /*CheckTemplate=*/true);
  if (!Shape)
    return false;

  // The qualifier, by the parser's own nested-name-specifier (which
  // annotates a template-id of a template after it).
  if (Shape->Name != 0) {
    if (P.Tok.isNot(tok::annot_cxxscope) &&
        (P.TryAnnotateCXXScopeToken() || P.Tok.isNot(tok::annot_cxxscope)))
      return false;
    Shape = macroCallName(P, 0, /*Bracketless=*/true);
    if (!Shape || Shape->Name != 1)
      return false;
  }

  // name! without a bracket is a call only of a macro. name<args>! is a
  // call (GCC), and so is [: M :]! (T2-SPLICEMAC).
  MacroCallParser Call(*this);
  SemaTokenInjection::MacroNameKind Kind =
      Shape->TemplateArgs
          ? SemaTokenInjection::MacroNameKind::RawMacro
          : Call.classifyName();
  if (Kind == SemaTokenInjection::MacroNameKind::None &&
      closerOf(peekToken(P, Shape->Bang + 1).getKind()) == tok::unknown)
    return false;
  Preprocessor::CurrentTokenMark Begin = P.PP.markCurrentToken(P.Tok);
  Call.parseFromName();
  Call.setDeclarationPart(Site);
  Call.splice(Begin, Site, Call.evaluate(/*Receiver=*/nullptr));
  return true;
}

bool TokenInjectionParser::spliceDecoratorMacro() {
  // Written with '!': an ordinary macro call.
  if (macroCallName(P, 0, /*Bracketless=*/true))
    return spliceRawMacroCall(MacroCallSite::Declaration);
  // [::] (identifier ::)* identifier [template-argument-list], then a
  // bracket or not: a call if the name denotes macros.
  if (!P.Tok.isOneOf(tok::identifier, tok::coloncolon, tok::annot_cxxscope))
    return false;
  // A '::' written with white space before it is diagnosed by the decorator
  // grammar (parseDecorator).
  for (unsigned I = P.Tok.is(tok::coloncolon) ? 1 : 0;
       peekToken(P, I).is(tok::identifier) &&
       peekToken(P, I + 1).is(tok::coloncolon);
       I += 2)
    if (peekToken(P, I + 1).hasLeadingSpace())
      return false;
  if (P.Tok.is(tok::coloncolon) ||
      (P.Tok.is(tok::identifier) && P.NextToken().is(tok::coloncolon))) {
    if (P.TryAnnotateCXXScopeToken() || P.Tok.isNot(tok::annot_cxxscope))
      return false;
  }
  CXXScopeSpec Qual;
  Token NameTok = P.Tok;
  if (P.Tok.is(tok::annot_cxxscope)) {
    P.Actions.RestoreNestedNameSpecifierAnnotation(
        P.Tok.getAnnotationValue(), P.Tok.getAnnotationRange(), Qual);
    NameTok = P.NextToken();
  }
  // A name with template arguments that ordinary lookup took for a template
  // (the implementation may have the macro's name).
  const IdentifierInfo *NameII = nullptr;
  SourceLocation NameLoc = NameTok.getLocation();
  if (NameTok.is(tok::identifier)) {
    NameII = NameTok.getIdentifierInfo();
  } else if (NameTok.is(tok::annot_template_id)) {
    auto *TemplateId =
        static_cast<TemplateIdAnnotation *>(NameTok.getAnnotationValue());
    NameII = TemplateId->Name;
    NameLoc = TemplateId->TemplateNameLoc;
  }
  if (!NameII)
    return false;
  if (P.Actions.TokenInjection().classifyMacroName(
          P.getCurScope(), Qual, const_cast<IdentifierInfo *>(NameII),
          NameLoc) != SemaTokenInjection::MacroNameKind::ExpressionMacro)
    return false;
  MacroCallParser Call(*this);
  Call.setImplicitBang();
  Preprocessor::CurrentTokenMark Begin = P.PP.markCurrentToken(P.Tok);
  Call.parseFromName();
  Call.setDeclarationPart(MacroCallSite::Declaration);
  Call.splice(Begin, MacroCallSite::Declaration, Call.evaluate(nullptr));
  return true;
}

//===----------------------------------------------------------------------===//
// Receiver calls obj.name!(...) (T2-RECV)
//===----------------------------------------------------------------------===//
//
// GCC (current tests, superseding IMPLEMENTATION_NOTES 100024/27/28): the
// receiver is the tokens as written of the postfix-expression left of the
// '.' or '->', within the layer of its first token: the source, or the
// expansion that token comes from; a receiver that starts inside an
// expansion is the rest of that expansion and then the tokens after the
// call that produced it. The expansion replaces the whole postfix-expression
// (receiver included), which is then parsed again from its start.

void TokenInjectionParser::logInjectedTokens(ArrayRef<Token> Toks) {
  if (!LogInjected)
    return;
  unsigned Entry = InjectedLog.size();
  InjectedLog.push_back({SmallVector<Token, 0>(Toks.begin(), Toks.end()), {}});
  // -fdump-lang-class-final: who made them and where, by the expansion the
  // newest relocated tokens are in (tokens re-injected from an earlier
  // expansion keep theirs).
  if (TokenInjectionDump *Dump =
          P.Actions.TokenInjection().getClassFinalDump()) {
    const SourceManager &SM = P.PP.getSourceManager();
    std::optional<SrcMgr::ExpansionInfo> Newest;
    SourceLocation::UIntTy NewestOffset = 0;
    for (const Token &T : Toks) {
      if (!T.getLocation().isMacroID())
        continue;
      const SrcMgr::SLocEntry &E =
          SM.getSLocEntry(SM.getFileID(T.getLocation()));
      if (!E.isExpansion() ||
          E.getExpansion().getKind() == SrcMgr::ExpansionKind::Macro)
        continue;
      if (!Newest || E.getOffset() > NewestOffset) {
        Newest = E.getExpansion();
        NewestOffset = E.getOffset();
      }
    }
    if (Newest) {
      TokenInjectionDump::Origin O = Dump->originOf(
          Newest->getExpansionLocStart(),
          Newest->getKind() == SrcMgr::ExpansionKind::MacroCall);
      InjectedLog.back().DumpWho = O.Who;
      InjectedLog.back().DumpWhere = O.Where;
    }
  }
  for (unsigned I = 0, N = Toks.size(); I != N; ++I)
    if (Toks[I].getLocation().isValid())
      InjectedTokenIndex[Toks[I].getLocation().getRawEncoding()].push_back(
          {Entry, I});
}

bool TokenInjectionParser::getReceiverTokens(
    SourceLocation Start, SourceLocation Op,
    SmallVectorImpl<Token> &Out) const {
  return collectLayerTokens(Start, Op, /*Inclusive=*/false, Out);
}

bool TokenInjectionParser::getWrittenTokens(
    SourceLocation First, SourceLocation Last,
    SmallVectorImpl<Token> &Out) const {
  return collectLayerTokens(First, Last, /*Inclusive=*/true, Out);
}

std::optional<unsigned>
TokenInjectionParser::getInjectedEntry(SourceLocation Loc) const {
  auto It = InjectedTokenIndex.find(Loc.getRawEncoding());
  if (It == InjectedTokenIndex.end() || It->second.empty())
    return std::nullopt;
  return It->second.back().first;
}

bool TokenInjectionParser::collectLayerTokens(
    SourceLocation Start, SourceLocation Stop, bool Inclusive,
    SmallVectorImpl<Token> &Out) const {
  const TokenRecorder *Rec = P.Actions.TokenInjection().getTokenRecorder();
  constexpr unsigned Source = ~0u;
  // The layer of a token and its index there, in the latest layer before
  // the entry \p Before. A token of an expansion that kept its location (an
  // argument of the call) is in the expansion, where the parser reads the
  // copy, and in the layer the call was in, where the stream goes on after
  // the expansion.
  auto Locate = [&](SourceLocation L, unsigned Before, unsigned &Entry,
                    size_t &Index) {
    auto It = InjectedTokenIndex.find(L.getRawEncoding());
    if (It != InjectedTokenIndex.end()) {
      for (const auto &[E, I] : llvm::reverse(It->second)) {
        if (E < Before) {
          Entry = E;
          Index = I;
          return true;
        }
      }
    }
    if (!Rec)
      return false;
    std::optional<unsigned> I = Rec->find(L);
    if (!I)
      return false;
    Entry = Source;
    Index = *I;
    return true;
  };
  unsigned Entry;
  size_t Index;
  if (!Locate(Start, Source, Entry, Index))
    return false;
  // Each step leaves an expansion for the layer it was spliced into.
  for (unsigned Steps = 0, MaxSteps = InjectedLog.size() + 1;
       Steps != MaxSteps; ++Steps) {
    ArrayRef<Token> Layer = Entry == Source
                                ? Rec->tokens()
                                : ArrayRef<Token>(InjectedLog[Entry].Tokens);
    for (; Index < Layer.size(); ++Index) {
      if (Layer[Index].getLocation() == Stop) {
        if (Inclusive)
          Out.push_back(Layer[Index]);
        return true;
      }
      Out.push_back(Layer[Index]);
    }
    if (Entry == Source)
      return false;
    SourceLocation End = InjectedLog[Entry].ReplacedEnd;
    if (End.isInvalid() || !Locate(End, Entry, Entry, Index))
      return false;
    ++Index;
  }
  return false;
}

bool TokenInjectionParser::spliceReceiverCall(ExprResult &LHS) {
  // '.' or '->', template_opt, a macro call name.
  unsigned I = P.GetLookAheadToken(1).is(tok::kw_template) ? 2 : 1;
  if (!macroCallName(P, I, /*Bracketless=*/true))
    return false;
  // The postfix-expression must have started where it is registered; a
  // suffix loop of something else (an Objective-C message, the recovery of
  // a constraint expression) does not splice.
  PostfixStartScope *Scope = InnermostPostfixStart;
  if (!Scope ||
      (LHS.isUsable() && !beginsAt(LHS.get()->getBeginLoc(), Scope->Start)))
    return false;

  // The call that onExpressionStatement() has chosen: stop here.
  if (StatementCall *SC = InnermostStatementCall;
      SC && SC->Dot == P.Tok.getLocation() && SC->Start == Scope->Start) {
    SC->Stopped = true;
    SC->Object = LHS;
    SC->Mark = Scope->Mark;
    return true;
  }

  MacroCallParser Call(*this);
  SemaTokenInjection::MacroExpansion Exp;
  if (!Call.parseReceiverCall(Scope->Start, LHS, Exp)) {
    LHS = ExprError();
    return true;
  }
  Call.splice(Scope->Mark, MacroCallSite::CastExpression, Exp);
  Scope->Restarted = true;
  LHS = Scope->Restart();
  return true;
}

//===----------------------------------------------------------------------===//
// Operator macros (T2-OPER-FORM)
//===----------------------------------------------------------------------===//
//
// GCC (IMPLEMENTATION_NOTES M8 item 100040, rounds 2026-12-01 b and
// 2026-12-02 b): the selection is made on the parse of the operator
// expression and stands; receiver = the left or only operand as written,
// args = the right operand or what is between the brackets; the tokens of
// the expression are replaced by the expansion, which is parsed from there
// as the replaced tokens would have been. Operators in the expansion select
// operator macros again (the depth limit stops a macro that expands to
// itself).

std::optional<TokenInjectionParser::OperandStart>
TokenInjectionParser::leftOperandStart(const ExprResult &LHS) const {
  if (!ReceiverSitesActive || !LastCastStart || !LHS.isUsable() ||
      !beginsAt(LHS.get()->getBeginLoc(), LastCastStart->Loc))
    return std::nullopt;
  return LastCastStart;
}

std::optional<ExprResult> TokenInjectionParser::parseRawBracketOperator(
    OverloadedOperatorKind Op, SourceLocation OpLoc, SourceLocation ArgsBegin,
    Expr *Object) {
  if (!ReceiverSitesActive)
    return std::nullopt;
  bool Ambiguous = false;
  FunctionDecl *Macro = P.Actions.TokenInjection().selectRawBracketMacro(
      Op, OpLoc, Object, Ambiguous);
  if (!Macro && !Ambiguous)
    return std::nullopt;
  tok::TokenKind Close = Op == OO_Subscript ? tok::r_square : tok::r_paren;
  CachedTokens Inside;
  P.ConsumeAndStoreUntil(Close, Inside, /*StopAtSemi=*/false,
                         /*ConsumeFinalToken=*/false);
  if (P.Tok.isNot(Close)) {
    P.Diag(P.Tok, diag::err_expected) << Close;
    return ExprResult(ExprError());
  }
  if (Ambiguous) {
    // Diagnosed; the tokens between the brackets are skipped.
    P.ConsumeAnyToken();
    return ExprResult(ExprError());
  }
  OperatorSite Site{OperatorForm::Bracket, OpLoc, Object->getBeginLoc(),
                    ArgsBegin, std::nullopt, Object, nullptr};
  Site.Selected = Macro;
  ExprResult Result;
  buildOperator(Site, [] { return ExprError(); }, Result);
  return Result;
}

bool TokenInjectionParser::buildOperator(const OperatorSite &Site,
                                         llvm::function_ref<ExprResult()> Build,
                                         ExprResult &Result) {
  if (!ReceiverSitesActive ||
      (!Site.Selected && !P.Actions.TokenInjection().mayHaveOperatorMacros())) {
    Result = Build();
    return false;
  }
  FunctionDecl *Macro = Site.Selected;
  if (!Macro) {
    SemaTokenInjection::OperatorMacroScope Scope(P.Actions.TokenInjection(),
                                                 Site.OpLoc);
    Result = Build();
    // Template code at an instantiation (T3-DEPMAC, T2-OPER-TMPL): the
    // operands are known, so the operator macro is selected now.
    if (!Scope.getSelected() && Result.isUsable() &&
        Result.get()->isTypeDependent() &&
        P.Actions.TokenInjection().isParsingTemplateCode())
      P.Actions.TokenInjection().selectKnownOperator(Result.get());
    Macro = Scope.getSelected();
  }
  if (!Macro)
    return false;
  Result = ExprError();

  // The replaced tokens start at Start; the closing bracket of a[...] and
  // a(...), and the '++' or '--' of a postfix operator, are the current
  // token, which is replaced too; otherwise the current token follows the
  // expression.
  std::optional<OperandStart> Start;
  PostfixStartScope *Scope = nullptr;
  SourceLocation ReceiverBegin, ReceiverEnd = Site.OpLoc;
  bool ReplacesCurrent = false;
  switch (Site.Form) {
  case OperatorForm::Binary:
    Start = Site.LeftStart;
    if (Start)
      ReceiverBegin = Start->Loc;
    break;
  case OperatorForm::Prefix:
  case OperatorForm::Postfix:
  case OperatorForm::Bracket: {
    SourceLocation First =
        Site.Form == OperatorForm::Prefix ? Site.OpLoc : Site.OperandBegin;
    Scope = InnermostPostfixStart;
    if (Scope && beginsAt(First, Scope->Start))
      Start = OperandStart{Scope->Start, Scope->Mark};
    if (Site.Form == OperatorForm::Prefix) {
      ReceiverBegin = Site.OperandBegin;
      ReceiverEnd = P.Tok.getLocation();
    } else {
      // The operand starts where the postfix-expression does (a token of
      // the parse cache there stands for it).
      ReceiverBegin = Start ? Start->Loc : Site.OperandBegin;
      ReplacesCurrent = true;
    }
    break;
  }
  }
  SmallVector<Token, 16> Receiver, Args;
  bool HasArgs =
      Site.Form == OperatorForm::Bracket || Site.Form == OperatorForm::Binary;
  if (!Start || !getReceiverTokens(ReceiverBegin, ReceiverEnd, Receiver) ||
      (HasArgs &&
       !getReceiverTokens(Site.ArgsBegin, P.Tok.getLocation(), Args))) {
    P.Diag(Site.OpLoc, diag::err_ti_macro_receiver_unavailable) << Macro;
    return false;
  }
  const SourceManager &SM = P.PP.getSourceManager();
  if (unsigned Max = P.getLangOpts().ExpansionDepth;
      Max && expansionDepth(SM, Site.OpLoc) >= Max) {
    P.Diag(Site.OpLoc, diag::err_ti_expansion_depth) << Max;
    return false;
  }
  // The operator begins the range of the expansion, so that an operator in
  // it is one expansion deeper (expansionDepth).
  SourceLocation Last =
      ReplacesCurrent ? P.Tok.getLocation() : P.PrevTokLocation;
  SourceRange Range(Site.OpLoc, Last);
  const TokenSequence *Seq = P.Actions.TokenInjection().ActOnOperatorMacro(
      P.getCurScope(), Macro, Receiver, Args, Site.OpLoc,
      SourceRange(Start->Loc, Last));
  if (!Seq)
    return false;

  // The parse cache: the operands as parsed.
  ParsedPieces Pieces;
  noteParsedPiece(Pieces, Receiver, Site.ReceiverExpr);
  noteParsedPiece(Pieces, Args, Site.ArgsExpr);
  SmallVector<Token, 32> Expansion(Seq->tokens().begin(), Seq->tokens().end());
  SmallVector<ParsedRun, 4> Runs;
  findParsedRuns(Expansion, 0, Pieces, Runs);
  P.PP.relocateInjectedTokens(Expansion, Range,
                              SrcMgr::ExpansionKind::MacroCall);
  prepareInjectedTokens(Expansion, Runs);
  // The stream goes on after the last replaced token.
  if (!InjectedLog.empty())
    InjectedLog.back().ReplacedEnd = Last;
  // The current token follows the expression: it stays after the expansion.
  if (!ReplacesCurrent)
    Expansion.push_back(P.Tok);
  spliceTokens(Start->Mark, Expansion);
  if (Scope) {
    Scope->Restarted = true;
    Result = Scope->Restart();
  } else {
    Result = P.ParseCastExpression(CastParseKind::AnyCastExpr);
  }
  return true;
}

//===----------------------------------------------------------------------===//
// The parse cache (T2-OPER-CACHE)
//===----------------------------------------------------------------------===//

void TokenInjectionParser::noteParsedPiece(ParsedPieces &Pieces,
                                           ArrayRef<Token> Toks, Expr *E) {
  // One token is as cheap to parse again, and may be meant as a name. An
  // expression that cannot stand for its tokens elsewhere: an overload set,
  // a bound member function, a braced list, a pack expansion, an erroneous
  // expression. A dependent one is code of the template, which the
  // expansion of a call decided with the known arguments is (T3-DEPMAC); a
  // call that depends on a template parameter otherwise waits and uses no
  // pieces.
  if (Toks.size() < 2 || !E || E->containsErrors() ||
      E->hasPlaceholderType() ||
      isa<OverloadExpr, InitListExpr, PackExpansionExpr>(E))
    return;
  Pieces.push_back({SmallVector<Token, 8>(Toks.begin(), Toks.end()), E});
}

/// Whether \p A and \p B are the same token: location, kind and value.
static bool sameToken(const Token &A, const Token &B) {
  if (A.getLocation() != B.getLocation() || A.getKind() != B.getKind() ||
      A.getLocation().isInvalid())
    return false;
  if (A.isAnnotation())
    return A.getAnnotationValue() == B.getAnnotationValue();
  return A.getIdentifierInfo() == B.getIdentifierInfo();
}

void TokenInjectionParser::findParsedRuns(ArrayRef<Token> Toks, unsigned From,
                                          const ParsedPieces &Pieces,
                                          SmallVectorImpl<ParsedRun> &Runs) {
  // GCC cp_materialize_injection: identity is by tokens, not by how the
  // macro produced them; a piece rebuilt from its tokens in the same order
  // is the same run.
  for (const ParsedPiece &Piece : Pieces) {
    ArrayRef<Token> PT = Piece.Tokens;
    unsigned Len = PT.size();
    bool First = true;
    for (unsigned I = From; I + Len <= Toks.size(); ++I) {
      unsigned K = 0;
      while (K != Len && sameToken(Toks[I + K], PT[K]))
        ++K;
      if (K != Len)
        continue;
      // Not where the tokens are no expression of their own: after '.',
      // '->', '::' or '^^', before '::', or as the whole operand of
      // decltype (which distinguishes x.m from (x.m)).
      tok::TokenKind Prev = I > From ? Toks[I - 1].getKind() : tok::eof;
      tok::TokenKind Next = I + Len < Toks.size() ? Toks[I + Len].getKind()
                                                  : tok::eof;
      if (Prev == tok::period || Prev == tok::arrow ||
          Prev == tok::coloncolon || Prev == tok::caretcaret ||
          Next == tok::coloncolon ||
          (Prev == tok::l_paren && Next == tok::r_paren && I >= From + 2 &&
           Toks[I - 2].is(tok::kw_decltype)))
        continue;
      if (llvm::any_of(Runs, [&](const ParsedRun &R) {
            return I < R.End && R.Begin < I + Len;
          }))
        continue;
      Runs.push_back({I, I + Len, &Piece, First});
      First = false;
      I += Len - 1;
    }
  }
  llvm::sort(Runs, [](const ParsedRun &A, const ParsedRun &B) {
    return A.Begin < B.Begin;
  });
}

ExprResult TokenInjectionParser::parseParsedOperand() {
  const auto *PO =
      static_cast<const ParsedOperand *>(P.Tok.getAnnotationValue());
  SourceLocation Loc = P.Tok.getLocation();
  P.ConsumeAnnotationToken();
  // The expression is used where it means the same: in the same function
  // and kind of context as where it was parsed. Elsewhere (a lambda in the
  // expansion, sizeof, noexcept, a requires-expression), and at a further
  // place, its tokens are parsed again as one operand. An element token
  // stands for its expression everywhere (it has no other tokens). In
  // template code parsed at an instantiation (T3-DEPMAC) the expression is
  // one of the instantiation; the substitution that follows keeps it.
  ExprResult E;
  if (PO->Element ||
      (PO->E && PO->Context == P.Actions.CurContext &&
       PO->Unevaluated == P.Actions.isUnevaluatedContext()))
    E = PO->E;
  else
    parseInPlace(PO->Tokens, Loc, &E, /*List=*/nullptr);
  if (E.isUsable())
    ParsedOperandStarts[E.get()->getBeginLoc().getRawEncoding()] = Loc;
  return E;
}

bool TokenInjectionParser::MacroCallParser::findStatementCall(
    TokenInjectionParser &TIP, StatementCall &SC) {
  Parser &P = TIP.P;
  // The first '.' or '->' outside brackets, before the ';' or a closing
  // bracket that ends the statement, followed by a macro call name. Braces
  // are brackets too (GCC stops at a '{': S{4}.decl!(k); is not a statement
  // macro there, KNOWN_ISSUES 62).
  unsigned Depth = 0;
  for (unsigned I = 0;; ++I) {
    const Token &T = peekToken(P, I);
    switch (T.getKind()) {
    case tok::eof:
      return false;
    case tok::semi:
      if (Depth == 0)
        return false;
      break;
    case tok::l_paren:
    case tok::l_square:
    case tok::l_brace:
      ++Depth;
      break;
    case tok::r_paren:
    case tok::r_square:
    case tok::r_brace:
      if (Depth == 0)
        return false;
      --Depth;
      break;
    case tok::period:
    case tok::arrow:
      // GCC: also a call without a bracket (the '!' then ends it).
      if (Depth == 0 &&
          macroCallName(P, I + 1, /*Bracketless=*/true)) {
        SC.Start = P.Tok.getLocation();
        SC.Dot = T.getLocation();
        return true;
      }
      break;
    default:
      break;
    }
  }
}

ExprResult TokenInjectionParser::MacroCallParser::parseUpToStatementCall(
    TokenInjectionParser &TIP, StatementCall &SC) {
  StatementCall *Prev = TIP.InnermostStatementCall;
  TIP.InnermostStatementCall = &SC;
  ExprResult E = TIP.P.ParseExpression();
  TIP.InnermostStatementCall = Prev;
  if (SC.Stopped && TIP.P.Tok.getLocation() != SC.Dot)
    SC.Stopped = false;
  return E;
}

TokenInjectionParser::ExprStmtHookResult
TokenInjectionParser::onExpressionStatement(Parser::ParsedStmtContext StmtCtx,
                                            StmtResult &Result,
                                            ExprResult &Expr) {
  if (!ReceiverSitesActive)
    return ExprStmtHookResult::None;
  StatementCall SC;
  if (!MacroCallParser::findStatementCall(*this, SC))
    return ExprStmtHookResult::None;
  Expr = MacroCallParser::parseUpToStatementCall(*this, SC);
  if (!SC.Stopped)
    return ExprStmtHookResult::Expression;

  // A statement macro: its expansion replaces the statement from its first
  // token, and the statement is parsed again.
  MacroCallParser Call(*this);
  SemaTokenInjection::MacroExpansion Exp;
  if (!Call.parseReceiverCall(SC.Start, SC.Object, Exp)) {
    Expr = ExprError();
    return ExprStmtHookResult::Expression;
  }
  Call.splice(SC.Mark, MacroCallSite::Statement, Exp);
  if (P.Tok.isOneOf(tok::r_brace, tok::eof)) {
    // Nothing is left of the statement.
    Result = P.Actions.ActOnNullStmt(P.PrevTokLocation);
    return ExprStmtHookResult::Restarted;
  }
  SourceLocation Loc = P.Tok.getLocation();
  Parser::StmtVector Stmts;
  Result = P.ParseStatementOrDeclaration(Stmts, StmtCtx);
  // A consteval block whose queue was drained as statements into Stmts.
  if (!Stmts.empty()) {
    if (Result.isUsable())
      Stmts.push_back(Result.get());
    Result = P.Actions.ActOnCompoundStmt(Loc, P.PrevTokLocation, Stmts,
                                         /*isStmtExpr=*/false);
  }
  return ExprStmtHookResult::Restarted;
}

bool TokenInjectionParser::MacroCallParser::spliceLeadingReceiverCall(
    TokenInjectionParser &TIP, MacroCallSite Site) {
  Parser &P = TIP.P;
  StatementCall SC;
  switch (Site) {
  case MacroCallSite::Declaration:
  case MacroCallSite::MemberDeclaration:
    // GCC kind 1 (Clang also at class scope, which GCC lacks: KNOWN_ISSUES
    // 65): a receiver call at the start of what is not a declaration.
    if (!findStatementCall(TIP, SC) || P.isDeclarationStatement())
      return false;
    break;
  case MacroCallSite::DeclSpecifier:
    // GCC kind -3: a type-specifier-seq starting with name.m!(...) or
    // name->m!(...) (or name.m!), which no type can start with.
    if (P.Tok.isNot(tok::identifier) ||
        !P.NextToken().isOneOf(tok::period, tok::arrow) ||
        !P.GetLookAheadToken(2).is(tok::identifier) ||
        !P.GetLookAheadToken(3).is(tok::exclaim))
      return false;
    SC.Start = P.Tok.getLocation();
    SC.Dot = P.NextToken().getLocation();
    break;
  default:
    return false;
  }
  SourceLocation StartLoc = SC.Start;
  parseUpToStatementCall(TIP, SC);
  if (!SC.Stopped) {
    // An expression where a declaration was expected; it has been parsed.
    if (Site != MacroCallSite::DeclSpecifier) {
      P.Diag(StartLoc, diag::err_expected_external_declaration);
      P.SkipUntil(tok::semi);
    }
    return true;
  }
  MacroCallParser Call(TIP);
  SemaTokenInjection::MacroExpansion Exp;
  if (!Call.parseReceiverCall(SC.Start, SC.Object, Exp))
    return true;
  Call.splice(SC.Mark, Site, Exp);
  return true;
}

// The test hook and the stress mode splice the same tokens at every site; the
// real calls (T2-CALL, T2-RECV) depend on Site.
//===----------------------------------------------------------------------===//
// Macros declared without '!' (recon/spec/behavior.md 3.10)
//===----------------------------------------------------------------------===//
//
// An identifier that ordinary lookup finds to be such a macro is a call of
// it wherever it stands, as a preprocessor macro is: the preprocessor asks
// at each identifier that names one (IdentifierInfo::isTIPlainMacro), where
// the name is lexed, so the lookup is that of the scope being parsed (in a
// template, the definition). A qualified name is read by the parser first:
// it is expanded at the splice sites. Tokens spliced into the stream (macro
// expansions) are expanded before they are spliced.

bool TokenInjectionParser::expandPlainCall(FunctionDecl *Macro,
                                           const Token &Name,
                                           ArrayRef<Token> Args,
                                           SourceRange Site,
                                           SmallVectorImpl<Token> &Out,
                                           const ConstevalBlockDecl **BlockOut) {
  Sema &S = P.Actions;
  const ConstevalBlockDecl *Block = nullptr;
  const TokenSequence *Seq = S.TokenInjection().expandPlainMacro(
      P.getCurScope(), Macro, Name.getLocation(), Args, Site, &Block);
  if (!Seq)
    return false;
  if (BlockOut)
    *BlockOut = Block;
  // 3.1: what the implementation queued itself comes first.
  if (Block) {
    sema::EffectJournal &J = S.TokenInjection().getEffectJournal();
    for (const sema::PendingInjection &E : J.takePendingInjections(Block)) {
      SmallVector<Token, 32> Toks;
      if (beginInjection(E.Target, E.Seq, E.Site, Toks))
        Out.append(Toks.begin(), Toks.end());
    }
  }
  size_t Queued = Out.size();
  Out.append(Seq->tokens().begin(), Seq->tokens().end());
  P.PP.relocateInjectedTokens(MutableArrayRef<Token>(Out).drop_front(Queued),
                              Site, SrcMgr::ExpansionKind::MacroCall);
  SmallVector<Token, 32> Prepared(Out.begin(), Out.end());
  prepareInjectedTokens(Prepared, /*Runs=*/{});
  Out.assign(Prepared.begin(), Prepared.end());
  // The macro's own name is not a call again (as in C).
  IdentifierInfo *II = Name.getIdentifierInfo();
  for (Token &T : Out)
    if (T.is(tok::identifier) && T.getIdentifierInfo() == II)
      T.setFlag(Token::DisableExpand);
  return true;
}

bool TokenInjectionParser::expandPlainMacro(Token &Name, bool HasArgs) {
  if (CollectingPlainArgs)
    return false;
  CXXScopeSpec NoSS;
  FunctionDecl *Macro = P.Actions.TokenInjection().findPlainMacro(
      P.getCurScope(), NoSS, Name.getIdentifierInfo(), Name.getLocation());
  if (!Macro)
    return false;
  // The arguments: the bracketed group after the name, the brackets
  // included (preprocessor macros in it are replaced as it is read).
  SmallVector<Token, 16> Args;
  SourceLocation End = Name.getLocation();
  std::optional<Token> After;
  if (HasArgs) {
    llvm::SaveAndRestore Collecting(CollectingPlainArgs, true);
    unsigned Depth = 0;
    do {
      Token T;
      P.PP.Lex(T);
      if (T.is(tok::eof)) {
        P.Diag(Name, diag::err_ti_macro_unterminated);
        After = T;
        break;
      }
      Args.push_back(T);
      if (T.isOneOf(tok::l_paren, tok::l_square, tok::l_brace))
        ++Depth;
      else if (T.isOneOf(tok::r_paren, tok::r_square, tok::r_brace))
        --Depth;
    } while (Depth);
    if (!Args.empty())
      End = Args.back().getLocation();
  }
  SmallVector<Token, 32> Expansion;
  // 2.9: the tokens after the call are read from the preprocessor into the
  // session and put back after the evaluation, but for those
  // queue_resume_at removes.
  beginInput(InputMode::Lexer);
  const ConstevalBlockDecl *Block = nullptr;
  if (!After)
    expandPlainCall(Macro, Name, Args, SourceRange(Name.getLocation(), End),
                    Expansion, &Block);
  auto [Skip, Input] = endInput(Block);
  // The token after a late-parsed member's tokens is not among them.
  size_t RestEnd = Input.Tail ? *Input.Tail : Input.Read.size();
  SmallVector<Token, 8> Rest(Input.Read.begin() +
                                 std::min<size_t>(Skip, RestEnd),
                             Input.Read.begin() + RestEnd);
  // The end of the file is lexed again.
  if (!Rest.empty() && Rest.back().is(tok::eof))
    Rest.pop_back();
  if (!Rest.empty()) {
    auto Buf = std::make_unique<Token[]>(Rest.size());
    std::copy(Rest.begin(), Rest.end(), Buf.get());
    P.PP.EnterTokenStream(std::move(Buf), Rest.size(),
                          /*DisableMacroExpansion=*/true, /*IsReinject=*/true);
  }
  if (After)
    Expansion.push_back(*After);
  if (!Expansion.empty()) {
    auto Buf = std::make_unique<Token[]>(Expansion.size());
    std::copy(Expansion.begin(), Expansion.end(), Buf.get());
    P.PP.EnterTokenStream(std::move(Buf), Expansion.size(),
                          /*DisableMacroExpansion=*/true, /*IsReinject=*/true);
  }
  return true;
}

void TokenInjectionParser::expandPlainMacrosIn(SmallVectorImpl<Token> &Toks) {
  CXXScopeSpec NoSS;
  // 1.1: the tokens of a literal among them are not looked up; the operand
  // of an interpolation that the literal fills in is code.
  TokenSequenceLiteralTracker Literals;
  SourceManager &SM = P.PP.getSourceManager();
  auto Note = [&](const Token &T) {
    Literals.note(T.getKind(),
                  T.is(tok::unknown) && Literals.inLiteralTokens() &&
                      T.getLength() == 1 && T.getLocation().isValid() &&
                      *SM.getCharacterData(T.getLocation()) == '\\');
  };
  for (unsigned I = 0; I < Toks.size();) {
    const Token &T = Toks[I];
    bool Candidate =
        !Literals.inLiteralTokens() &&
        T.is(tok::identifier) && !T.isExpandDisabled() &&
        T.getIdentifierInfo()->isTIPlainMacro() &&
        !(I && Toks[I - 1].isOneOf(tok::period, tok::arrow,
                                   tok::coloncolon)) &&
        !(I + 1 < Toks.size() && Toks[I + 1].is(tok::exclaim));
    FunctionDecl *Macro =
        Candidate ? P.Actions.TokenInjection().findPlainMacro(
                        P.getCurScope(), NoSS, T.getIdentifierInfo(),
                        T.getLocation())
                  : nullptr;
    if (!Macro) {
      Note(T);
      ++I;
      continue;
    }
    Token Name = T;
    unsigned E = I + 1;
    if (E < Toks.size() && Toks[E].is(tok::l_paren)) {
      unsigned Depth = 0;
      for (; E < Toks.size(); ++E) {
        if (Toks[E].isOneOf(tok::l_paren, tok::l_square, tok::l_brace))
          ++Depth;
        else if (Toks[E].isOneOf(tok::r_paren, tok::r_square, tok::r_brace) &&
                 --Depth == 0)
          break;
      }
      if (E == Toks.size()) {
        P.Diag(Name, diag::err_ti_macro_unterminated);
        E = I + 1;
      } else {
        ++E;
      }
    }
    SmallVector<Token, 16> Args(Toks.begin() + I + 1, Toks.begin() + E);
    SmallVector<Token, 32> Expansion;
    SourceRange Site(Name.getLocation(),
                     Args.empty() ? Name.getLocation()
                                  : Args.back().getLocation());
    expandPlainCall(Macro, Name, Args, Site, Expansion);
    Toks.erase(Toks.begin() + I, Toks.begin() + E);
    Toks.insert(Toks.begin() + I, Expansion.begin(), Expansion.end());
    // The expansion is read again (its own name is not expanded).
  }
}

//===----------------------------------------------------------------------===//
// The tokens after a block or a macro call (recon/spec/behavior.md 2.9)
//===----------------------------------------------------------------------===//
//
// A session lasts while a consteval block or a macro call is evaluated. Its
// tokens are read on demand: by the parser's lookahead (cached by the
// preprocessor, so that the parser reads them again afterwards) or, for a
// macro without '!' expanded as it is lexed, from the preprocessor into the
// session (put back after the evaluation). They are preprocessed, but macros
// without '!' are not expanded while they are read; those that stay are
// expanded when the session ends. queue_resume_at removes the first tokens
// of the session where the queued tokens are put in.

void TokenInjectionParser::beginInput(InputMode Mode) {
  InputSession S;
  S.Id = NextInputSession++;
  S.Mode = Mode;
  S.Current = P.Tok.getLocation();
  InputSessions.push_back(std::move(S));
}

unsigned TokenInjectionParser::inputSession(const InjectionSource &Source) {
  if (InputSessions.empty())
    return 0;
  InputSession &S = InputSessions.back();
  if (!S.Bound) {
    S.Source = Source;
    S.Bound = true;
  }
  return S.Source == Source ? S.Id : 0;
}

bool TokenInjectionParser::fillInput(InputSession &S, unsigned Offset) {
  while (!S.End && !S.Tail && S.Read.size() <= Offset) {
    unsigned I = S.Read.size();
    Token T;
    if (S.Mode == InputMode::Lexer) {
      bool Was = P.PP.suspendTIPlainMacros(true);
      P.PP.Lex(T);
      P.PP.suspendTIPlainMacros(Was);
    } else {
      // The parser reads something else now (a well-formedness trial): the
      // tokens read before stay readable.
      if (P.Tok.getLocation() != S.Current)
        return false;
      unsigned Ahead = S.Mode == InputMode::AtCurrent ? I : I + 1;
      bool Was = P.PP.suspendTIPlainMacros(true);
      T = peekToken(P, Ahead);
      P.PP.suspendTIPlainMacros(Was);
    }
    if (T.is(tok::eof) && !LateInputEnds.empty() &&
        T.getEofData() == LateInputEnds.back().first) {
      // The end of tokens parsed after their class: the token written after
      // them, which the class's parse has read, and nothing past it.
      if (S.Mode == InputMode::Lexer)
        P.PP.EnterToken(T, /*IsReinject=*/true);
      S.Tail = I;
      const Token &After = LateInputEnds.back().second;
      if (After.isNot(tok::unknown)) {
        S.Read.push_back(After);
        if (S.Depth == 0 &&
            After.isOneOf(tok::r_paren, tok::r_square, tok::r_brace))
          S.End = I;
      }
      break;
    }
    S.Read.push_back(T);
    if (T.is(tok::eof))
      S.End = I;
    else if (T.isOneOf(tok::l_paren, tok::l_square, tok::l_brace))
      ++S.Depth;
    else if (T.isOneOf(tok::r_paren, tok::r_square, tok::r_brace)) {
      if (S.Depth == 0)
        S.End = I;
      else
        --S.Depth;
    }
  }
  return true;
}

TokenInjectionSema::InputRead
TokenInjectionParser::inputToken(unsigned Session, unsigned Offset,
                                 Token &Tok) {
  for (InputSession &S : InputSessions) {
    if (S.Id != Session)
      continue;
    if (!fillInput(S, Offset) && Offset >= S.Read.size())
      return TokenInjectionSema::InputRead::Gone;
    if (S.End && Offset >= *S.End)
      return TokenInjectionSema::InputRead::End;
    if (Offset >= S.Read.size())
      return TokenInjectionSema::InputRead::Gone;
    Tok = S.Read[Offset];
    return TokenInjectionSema::InputRead::Token;
  }
  return TokenInjectionSema::InputRead::Gone;
}

unsigned TokenInjectionParser::takeInputSkip(const ConstevalBlockDecl *Block) {
  if (!Block || InputSessions.empty())
    return 0;
  auto R = P.Actions.TokenInjection().getEffectJournal().takeResume(Block);
  if (!R || R->first != InputSessions.back().Id)
    return 0;
  return InputSessions.back().Skipped = R->second;
}

std::pair<unsigned, TokenInjectionParser::InputSession>
TokenInjectionParser::endInput(const ConstevalBlockDecl *Block) {
  unsigned Skip = takeInputSkip(Block);
  InputSession S = InputSessions.pop_back_val();
  Skip = std::max(Skip, S.Skipped);
  return {Skip, std::move(S)};
}

void TokenInjectionParser::expandPeekedPlainMacros(const InputSession &S,
                                                   unsigned Skip) {
  if (S.Mode == InputMode::Lexer)
    return;
  auto IsCandidate = [](const Token &T) {
    return T.is(tok::identifier) && !T.isExpandDisabled() &&
           T.getIdentifierInfo()->isTIPlainMacro();
  };
  // The parser's current token was lexed before the session.
  unsigned First = std::max(Skip, S.Mode == InputMode::AtCurrent ? 1u : 0u);
  bool Any = false;
  for (unsigned I = First, N = S.Read.size(); I < N; ++I)
    Any = Any || IsCandidate(S.Read[I]);
  if (!Any)
    return;
  // The tokens not read yet, after the current token (which tells whether
  // the first follows '.', '->' or '::'), and enough after them to hold the
  // bracketed arguments of the last use.
  SmallVector<Token, 32> Toks;
  Toks.push_back(P.Tok);
  Toks.back().setFlag(Token::DisableExpand);
  ArrayRef<Token> Unread = P.PP.getUnreadCachedTokens();
  Toks.append(Unread.begin(), Unread.end());
  bool Was = P.PP.suspendTIPlainMacros(true);
  for (bool More = true; More;) {
    More = false;
    for (unsigned I = 1; I < Toks.size() && !More; ++I) {
      if (!IsCandidate(Toks[I]))
        continue;
      if (I + 1 == Toks.size()) {
        More = Toks[I].isNot(tok::eof);
        break;
      }
      if (Toks[I + 1].isNot(tok::l_paren))
        continue;
      unsigned Depth = 0, E = I + 1;
      for (; E < Toks.size(); ++E) {
        if (Toks[E].isOneOf(tok::l_paren, tok::l_square, tok::l_brace))
          ++Depth;
        else if (Toks[E].isOneOf(tok::r_paren, tok::r_square, tok::r_brace) &&
                 --Depth == 0)
          break;
      }
      More = E == Toks.size() && Toks.back().isNot(tok::eof);
    }
    if (More)
      Toks.push_back(P.GetLookAheadToken(Toks.size()));
  }
  P.PP.suspendTIPlainMacros(Was);
  expandPlainMacrosIn(Toks);
  P.PP.replaceUnreadCachedTokens(ArrayRef<Token>(Toks).drop_front());
}

bool TokenInjectionParser::splicePlainMacroCall(MacroCallSite Site) {
  // [::] (identifier ::)* name, the qualifier possibly annotated already,
  // name naming macros declared without '!'.
  if (!P.Tok.isOneOf(tok::identifier, tok::coloncolon, tok::annot_cxxscope))
    return false;
  unsigned I = 0;
  if (P.Tok.is(tok::annot_cxxscope)) {
    I = 1;
  } else {
    if (P.Tok.is(tok::coloncolon))
      I = 1;
    while (peekToken(P, I).is(tok::identifier) &&
           peekToken(P, I + 1).is(tok::coloncolon))
      I += 2;
    if (I == 0)
      return false;
  }
  const Token &NameTok = peekToken(P, I);
  if (NameTok.isNot(tok::identifier) ||
      !NameTok.getIdentifierInfo()->isTIPlainMacro() ||
      peekToken(P, I + 1).is(tok::exclaim))
    return false;
  if (P.Tok.isNot(tok::annot_cxxscope) &&
      (P.TryAnnotateCXXScopeToken() || P.Tok.isNot(tok::annot_cxxscope)))
    return false;
  CXXScopeSpec SS;
  P.Actions.RestoreNestedNameSpecifierAnnotation(
      P.Tok.getAnnotationValue(), P.Tok.getAnnotationRange(), SS);
  Token Name = P.NextToken();
  if (Name.isNot(tok::identifier))
    return false;
  FunctionDecl *Macro = P.Actions.TokenInjection().findPlainMacro(
      P.getCurScope(), SS, Name.getIdentifierInfo(), Name.getLocation());
  if (!Macro)
    return false;
  Preprocessor::CurrentTokenMark Begin = P.PP.markCurrentToken(P.Tok);
  P.ConsumeAnnotationToken();
  SourceLocation End = P.ConsumeToken();
  SmallVector<Token, 16> Args;
  bool KeepCurrent = true, Unterminated = false;
  if (P.Tok.is(tok::l_paren)) {
    Token Open = P.Tok;
    SmallVector<Token, 16> Inner;
    parseMacroArguments(Inner, Unterminated);
    Args.push_back(Open);
    Args.append(Inner.begin(), Inner.end());
    if (!Unterminated) {
      Args.push_back(P.Tok);
      End = P.Tok.getLocation();
      KeepCurrent = false;
    }
  }
  SmallVector<Token, 32> Expansion;
  // 2.9: the tokens after the call; what queue_resume_at removes is
  // replaced with the call.
  beginInput(KeepCurrent ? InputMode::AtCurrent : InputMode::AfterCurrent);
  const ConstevalBlockDecl *Block = nullptr;
  if (!Unterminated)
    expandPlainCall(Macro, Name, Args, SourceRange(Name.getLocation(), End),
                    Expansion, &Block);
  auto [Skip, Input] = endInput(Block);
  for (unsigned I = 0; I != Skip; ++I)
    P.ConsumeAnyToken();
  if (KeepCurrent || Unterminated)
    Expansion.push_back(P.Tok);
  spliceTokens(Begin, Expansion);
  expandPeekedPlainMacros(Input, Skip);
  return true;
}

bool TokenInjectionParser::spliceMacroCall(MacroCallSite Site) {
  const LangOptions &LangOpts = P.getLangOpts();
  if (P.Tok.is(tok::l_paren)) {
    if (LangOpts.TokenInjection && P.NextToken().is(tok::kw_consteval) &&
        P.GetLookAheadToken(2).is(tok::l_brace))
      return spliceConstevalBlock(Site);
    return false;
  }
  if (LangOpts.TokenInjectionTestHooks && P.Tok.is(tok::identifier) &&
      P.Tok.getIdentifierInfo()->isStr("__ti_test_splice") &&
      P.NextToken().is(tok::exclaim) && P.GetLookAheadToken(2).is(tok::l_paren))
    return spliceTestMacroCall();
  if (LangOpts.ProcMacro &&
      (splicePlainMacroCall(Site) || spliceRawMacroCall(Site) ||
       (ReceiverSitesActive &&
        MacroCallParser::spliceLeadingReceiverCall(*this, Site))))
    return true;
  if (LangOpts.TokenSpliceStress)
    return spliceStressRun();
  return false;
}

bool TokenInjectionParser::spliceConstevalBlock(MacroCallSite Site) {
  SourceLocation Start = P.Tok.getLocation();
  SourceManager &SM = P.PP.getSourceManager();
  Preprocessor::CurrentTokenMark Begin = P.PP.markCurrentToken(P.Tok);
  unsigned Max = P.getLangOpts().ExpansionDepth;
  if (Max && expansionDepth(SM, Start) >= Max) {
    P.Diag(Start, diag::err_ti_expansion_depth) << Max;
    P.ConsumeParen();
    P.SkipUntil(tok::r_paren, Parser::StopAtSemi | Parser::StopBeforeMatch);
    if (P.Tok.is(tok::r_paren)) {
      // An invalid expression stands for the construct, so that nothing more
      // is reported about it.
      SmallVector<Token, 1> Expansion;
      if (Site != MacroCallSite::Declaration &&
          Site != MacroCallSite::MemberDeclaration) {
        Token Placeholder;
        Placeholder.startToken();
        Placeholder.setKind(tok::annot_primary_expr);
        Placeholder.setLocation(Start);
        Placeholder.setAnnotationEndLoc(P.Tok.getLocation());
        Parser::setExprAnnotation(Placeholder, ExprError());
        Expansion.push_back(Placeholder);
      }
      spliceTokens(Begin, Expansion);
    }
    return true;
  }
  if (P.Actions.CurContext->isDependentContext() && !InBaseSpecifier &&
      !P.Actions.TokenInjection().isParsingTemplateCode()) {
    // In a template the block runs at each instantiation (2.4, 2.6): the
    // construct waits, as one expression, for the instantiation, which
    // parses its tokens again (InjectedTokensExpr). In a block of a templated
    // function the rest of the block waits instead (onBlockStatementStart).
    SmallVector<Token, 32> Toks;
    Toks.push_back(P.Tok);
    P.ConsumeParen();
    CachedTokens Body;
    if (!P.ConsumeAndStoreUntil(tok::r_paren, Body, /*StopAtSemi=*/false,
                                /*ConsumeFinalToken=*/false)) {
      P.Diag(P.Tok, diag::err_expected) << tok::r_paren;
      return true;
    }
    Toks.append(Body.begin(), Body.end());
    Toks.push_back(P.Tok);
    SourceRange Range(Start, P.Tok.getLocation());
    ExprResult E = ExprError();
    if (Site == MacroCallSite::Declaration ||
        Site == MacroCallSite::MemberDeclaration) {
      // Where declarations stand, the construct is the consteval block it
      // contains: it runs at each instantiation and its tokens are read
      // there, in place (2.4, 2.6).
      SmallVector<Token, 32> Block(Body.begin(), Body.end());
      spliceTokens(Begin, Block);
      return true;
    }
    if (Site == MacroCallSite::DeclSpecifier ||
        Site == MacroCallSite::DeclSpecifierScan) {
      P.Diag(Start, diag::err_ti_paren_block_dependent);
    } else {
      InjectionSite At = P.Actions.TokenInjection().captureWaitingSite(
          P.getCurScope(), P.Actions.CurContext, P.TemplateParameterDepth,
          Start);
      E = P.Actions.TokenInjection().BuildInjectedTokensExpr(
          At, TokenSequence::create(P.Actions.Context, Toks), Range,
          /*Operands=*/{}, InjectedTokensCall());
    }
    SmallVector<Token, 1> Expansion;
    if (Site != MacroCallSite::Declaration &&
        Site != MacroCallSite::MemberDeclaration) {
      Token Placeholder;
      Placeholder.startToken();
      Placeholder.setKind(tok::annot_primary_expr);
      Placeholder.setLocation(Start);
      Placeholder.setAnnotationEndLoc(Range.getEnd());
      Parser::setExprAnnotation(Placeholder, E);
      Expansion.push_back(Placeholder);
    }
    spliceTokens(Begin, Expansion);
    return true;
  }
  if (P.TemplateParameterDepth > 0 &&
      !P.Actions.TokenInjection().isParsingTemplateCode()) {
    // Spec 3.7: in a template, outside of a function body and a class body
    // (the declaration of a function, alias or variable template), the block
    // runs at the definition and its result is ordinary template code. It
    // runs where the template is declared, without the template parameters
    // (a use of one is an error).
    P.ConsumeParen();
    CachedTokens Body;
    if (!P.ConsumeAndStoreUntil(tok::r_paren, Body, /*StopAtSemi=*/false,
                                /*ConsumeFinalToken=*/false)) {
      P.Diag(P.Tok, diag::err_expected) << tok::r_paren;
      return true;
    }
    // In a base-specifier the class is not entered yet: the block runs in
    // the scope around it.
    DeclContext *DC = P.Actions.CurContext;
    if (InBaseSpecifier)
      while (DC->isRecord())
        DC = DC->getParent();
    InjectionContext Ctx;
    Ctx.Loc = Start;
    Ctx.Context = DC;
    Ctx.Owner = cast<Decl>(DC);
    InjectedResult Result;
    SmallVector<Token, 32> Toks(Body.begin(), Body.end());
    InParenBlock = true;
    ParenBlockTokens.clear();
    // In a class (a member template), the block is a member of it.
    if (auto *RD = dyn_cast<CXXRecordDecl>(DC)) {
      Ctx.OpenClass = P.Actions.OpenEntity().getOpenClass(RD);
      Ctx.Access = AS_public;
    }
    ParseInjected(DC->isRecord()
                      ? InjectedPosition::MemberSpecification
                      : InjectedPosition::DeclarationSeq,
                  Toks, Ctx, Result);
    InParenBlock = false;
    SmallVector<Token, 32> Expansion = std::move(ParenBlockTokens);
    ParenBlockTokens.clear();
    spliceTokens(Begin, Expansion);
    return true;
  }
  P.ConsumeParen();
  SourceLocation DeclEnd;
  InParenBlock = true;
  ParenBlockTokens.clear();
  P.ParseConstevalBlockDeclaration(DeclEnd);
  // An invalid block does not reach onAfterConstevalBlock.
  InParenBlock = false;
  SmallVector<Token, 32> Expansion = std::move(ParenBlockTokens);
  ParenBlockTokens.clear();
  if (P.Tok.isNot(tok::r_paren)) {
    P.Diag(P.Tok, diag::err_expected) << tok::r_paren;
    P.Diag(Start, diag::note_matching) << tok::l_paren;
    if (!P.SkipUntil(tok::r_paren, Parser::StopAtSemi | Parser::StopBeforeMatch))
      return true;
  }
  // The construct, brackets included, is replaced by what the block queued;
  // reading goes on from the first of these tokens.
  spliceTokens(Begin, Expansion);
  return true;
}

//===----------------------------------------------------------------------===//
// Expression macros (T2-OPER)
//===----------------------------------------------------------------------===//

/// The number of tokens of the operator-function-id after 'operator' that
/// starts at the \p I-th token (GCC cp_macro_operator_id_length): one
/// overloadable punctuator, '()', '[]' or 'co_await'; 0 if there is none
/// (conversion functions, literal operators, new and delete declare no
/// macro).
static unsigned operatorIdLength(Parser &P, unsigned I) {
  switch (peekToken(P, I).getKind()) {
  case tok::l_paren:
    return peekToken(P, I + 1).is(tok::r_paren) ? 2 : 0;
  case tok::l_square:
    return peekToken(P, I + 1).is(tok::r_square) ? 2 : 0;
#define OVERLOADED_OPERATOR_MULTI(Name, Spelling, Unary, Binary, MemberOnly)
#define OVERLOADED_OPERATOR(Name, Spelling, Token, Unary, Binary, MemberOnly)  \
  case tok::Token:
#include "clang/Basic/OperatorKinds.def"
    return 1;
  default:
    return 0;
  }
}

/// A token of kind \p K at \p Loc for the rewrite of a macro declaration.
static Token makeRewriteToken(Preprocessor &PP, tok::TokenKind K,
                              SourceLocation Loc) {
  Token T;
  T.startToken();
  T.setKind(K);
  T.setLocation(Loc);
  if (const char *Spelling = tok::getKeywordSpelling(K)) {
    T.setIdentifierInfo(PP.getIdentifierInfo(Spelling));
    T.setLength(strlen(Spelling));
  } else if (const char *Punct = tok::getPunctuatorSpelling(K)) {
    T.setLength(strlen(Punct));
  }
  return T;
}

void TokenInjectionParser::rewriteMacroDeclaration(
    DeclSpec &DS, Parser::DeclSpecContext DSC) {
  using Ctx = Parser::DeclSpecContext;
  if (DSC != Ctx::DSC_normal && DSC != Ctx::DSC_class &&
      DSC != Ctx::DSC_top_level)
    return;

  // friend_opt consteval, then name ! or an operator-function-id, then '('.
  unsigned I = 0;
  bool WroteFriend = P.Tok.is(tok::kw_friend);
  if (WroteFriend)
    ++I;
  if (peekToken(P, I).isNot(tok::kw_consteval))
    return;
  unsigned NameIdx = I + 1, NameLen;
  bool IsOperator = false;
  // name<args>! of an explicit specialization: the template arguments end
  // before the '!'.
  unsigned BangIdx = NameIdx + 1;
  if (peekToken(P, NameIdx).is(tok::identifier) &&
      peekToken(P, BangIdx).is(tok::less)) {
    int Angles = 0;
    unsigned Depth = 0;
    for (;; ++BangIdx) {
      const Token &T = peekToken(P, BangIdx);
      if (T.isOneOf(tok::eof, tok::semi))
        return;
      if (T.isOneOf(tok::l_paren, tok::l_square, tok::l_brace))
        ++Depth;
      else if (T.isOneOf(tok::r_paren, tok::r_square, tok::r_brace) &&
               Depth-- == 0)
        return;
      else if (!Depth && T.is(tok::less))
        ++Angles;
      else if (!Depth && T.is(tok::greater))
        --Angles;
      else if (!Depth && T.is(tok::greatergreater))
        Angles -= 2;
      if (Angles <= 0)
        break;
    }
    if (Angles < 0)
      return;
    ++BangIdx;
  }
  bool NoBang = false;
  if (peekToken(P, NameIdx).is(tok::identifier) &&
      peekToken(P, BangIdx).is(tok::exclaim)) {
    NameLen = BangIdx - NameIdx;
  } else if (peekToken(P, NameIdx).is(tok::kw_operator)) {
    unsigned L = operatorIdLength(P, NameIdx + 1);
    if (!L)
      return;
    NameLen = 1 + L;
    IsOperator = true;
  } else if (peekToken(P, NameIdx).is(tok::identifier) &&
             peekToken(P, NameIdx + 1).is(tok::l_paren)) {
    // recon/spec/behavior.md 3.10: consteval name(...) = impl;
    NameLen = 1;
    NoBang = true;
  } else {
    return;
  }
  unsigned OpenIdx = NameIdx + NameLen + (IsOperator || NoBang ? 0 : 1);
  if (peekToken(P, OpenIdx).isNot(tok::l_paren))
    return;

  // The parameter list, by brackets.
  unsigned CloseIdx = OpenIdx, Depth = 0;
  for (;; ++CloseIdx) {
    const Token &T = peekToken(P, CloseIdx);
    if (T.is(tok::eof))
      return;
    if (T.isOneOf(tok::l_paren, tok::l_square, tok::l_brace))
      ++Depth;
    else if (T.isOneOf(tok::r_paren, tok::r_square, tok::r_brace) &&
             --Depth == 0)
      break;
  }

  // '= impl ;'. An operator-function-id declaration without '= x' (or with
  // '= default', '= delete') is an ordinary declaration (GCC).
  const Token &After = peekToken(P, CloseIdx + 1);
  bool HasEq = After.is(tok::equal);
  if (IsOperator &&
      (!HasEq || peekToken(P, CloseIdx + 2)
                     .isOneOf(tok::kw_default, tok::kw_delete, tok::semi)))
    return;
  // Without '!', only 'name ( params ) = impl' is a macro (a constructor
  // '= default', '= delete' is not).
  if (NoBang &&
      (!HasEq || peekToken(P, CloseIdx + 2)
                     .isOneOf(tok::kw_default, tok::kw_delete, tok::semi,
                              tok::numeric_constant)))
    return;

  std::string Display = "'";
  for (unsigned J = NameIdx; J != NameIdx + NameLen; ++J) {
    const Token &T = peekToken(P, J);
    if (J != NameIdx && T.is(tok::identifier))
      Display += ' ';
    const char *Punct = tok::getPunctuatorSpelling(T.getKind());
    Display += Punct ? std::string(Punct) : P.PP.getSpelling(T);
    if (J == NameIdx && IsOperator &&
        (peekToken(P, J + 1).is(tok::kw_co_await)))
      Display += ' ';
  }
  Display += "'";

  // The last token replaced, the end of the implementation, and whether a
  // ';' must be supplied (none follows the replaced tokens).
  unsigned Last, ImplEnd = 0;
  bool AddSemi = false, Erroneous = false;
  SourceLocation EqLoc = After.getLocation();
  if (HasEq) {
    unsigned J = CloseIdx + 2;
    Depth = 0;
    for (;; ++J) {
      const Token &T = peekToken(P, J);
      if (T.is(tok::eof) ||
          (Depth == 0 && T.isOneOf(tok::semi, tok::r_brace, tok::r_paren,
                                   tok::r_square)))
        break;
      if (T.isOneOf(tok::l_paren, tok::l_square, tok::l_brace))
        ++Depth;
      else if (T.isOneOf(tok::r_paren, tok::r_square, tok::r_brace))
        --Depth;
    }
    ImplEnd = J;
    Last = J - 1;
    AddSemi = peekToken(P, J).isNot(tok::semi);
    if (ImplEnd == CloseIdx + 2) {
      P.Diag(peekToken(P, J), diag::err_ti_macro_decl_empty_impl)
          << IsOperator << Display;
      Erroneous = true;
    }
  } else {
    P.Diag(After, diag::err_ti_macro_decl_expected_impl) << IsOperator
                                                          << Display;
    Erroneous = true;
    Last = CloseIdx;
    if (After.is(tok::l_brace)) {
      // A body: skip it.
      unsigned J = CloseIdx + 1;
      Depth = 0;
      for (;; ++J) {
        const Token &T = peekToken(P, J);
        if (T.is(tok::eof))
          break;
        if (T.is(tok::l_brace))
          ++Depth;
        else if (T.is(tok::r_brace) && --Depth == 0)
          break;
      }
      Last = J;
    } else if (After.isNot(tok::semi)) {
      // Something else after the parameters (a cv-qualifier before
      // '= impl', say): the rest of the declaration goes with it, up to its
      // ';' (GCC: one error).
      unsigned J = CloseIdx + 1;
      Depth = 0;
      for (;; ++J) {
        const Token &T = peekToken(P, J);
        if (T.is(tok::eof) ||
            (Depth == 0 && T.isOneOf(tok::semi, tok::r_brace, tok::r_paren,
                                     tok::r_square)))
          break;
        if (T.isOneOf(tok::l_paren, tok::l_square, tok::l_brace))
          ++Depth;
        else if (T.isOneOf(tok::r_paren, tok::r_square, tok::r_brace))
          --Depth;
      }
      Last = J - 1;
    }
    AddSemi = peekToken(P, Last + 1).isNot(tok::semi);
  }

  if (NoBang && !(CloseIdx == OpenIdx + 2 &&
                  peekToken(P, OpenIdx + 1).is(tok::ellipsis))) {
    P.Diag(peekToken(P, OpenIdx), diag::err_ti_plain_macro_params);
    Erroneous = true;
  }
  bool InBlock = DSC == Ctx::DSC_normal &&
                 P.Actions.CurContext->isFunctionOrMethod();
  if (InBlock) {
    P.Diag(peekToken(P, NameIdx), diag::err_ti_macro_decl_in_block)
        << IsOperator;
    Erroneous = true;
  }

  // Take the tokens.
  Preprocessor::CurrentTokenMark Begin = P.PP.markCurrentToken(P.Tok);
  SmallVector<Token, 32> Written;
  for (unsigned J = 0;; ++J) {
    Written.push_back(P.Tok);
    if (J == Last)
      break;
    P.ConsumeAnyToken();
  }

  // The rewrite: 'impl ;' (the ';' marked by the location of '='), then
  // the declaration. The implementation is a name (spec 3.1), resolved as
  // one (SemaTokenInjection::ActOnMacroDeclaration).
  SmallVector<Token, 32> Rewrite;
  bool ParseImpl = HasEq && !Erroneous;
  if (ParseImpl) {
    Rewrite.append(Written.begin() + CloseIdx + 2, Written.begin() + ImplEnd);
    Rewrite.push_back(makeRewriteToken(P.PP, tok::semi, EqLoc));
  }
  const Token &ConstevalTok = Written[I];
  // 3.5: at class scope a macro is a member, named through the class, unless
  // it is declared a friend. An operator macro follows the rules of operator
  // overloading (3.6): at class scope it is an ordinary member operator.
  if (DSC == Ctx::DSC_class && !WroteFriend && !IsOperator)
    Rewrite.push_back(
        makeRewriteToken(P.PP, tok::kw_static, ConstevalTok.getLocation()));
  Rewrite.append(Written.begin(), Written.begin() + NameIdx);
  SourceLocation NameLoc = Written[NameIdx].getLocation();
  for (tok::TokenKind K :
       {tok::kw_decltype, tok::l_paren, tok::kw_auto, tok::r_paren})
    Rewrite.push_back(makeRewriteToken(P.PP, K, NameLoc));
  if (IsOperator || NoBang) {
    // 3.10: a macro without '!' is declared with its name.
    Rewrite.append(Written.begin() + NameIdx,
                   Written.begin() + NameIdx + NameLen);
  } else {
    // The name is the identifier "name!" (3.5), followed by the template
    // arguments of an explicit specialization.
    Token Id = Written[NameIdx];
    Id.setIdentifierInfo(P.Actions.TokenInjection().getMacroIdentifier(
        Written[NameIdx].getIdentifierInfo()));
    Rewrite.push_back(Id);
    Rewrite.append(Written.begin() + NameIdx + 1,
                   Written.begin() + NameIdx + NameLen);
  }
  // The parameters, without a 'this' before the first one; a member operator
  // macro keeps it (an explicit object parameter, 3.6).
  unsigned FirstParam = OpenIdx + 1;
  bool MemberOperator = IsOperator && DSC == Ctx::DSC_class && !WroteFriend;
  bool HasThis = Written[FirstParam].is(tok::kw_this);
  bool Receiver = !IsOperator && HasThis;
  Rewrite.push_back(Written[OpenIdx]);
  Rewrite.append(Written.begin() + FirstParam +
                     (HasThis && !MemberOperator ? 1 : 0),
                 Written.begin() + CloseIdx + 1);
  if (AddSemi)
    Rewrite.push_back(
        makeRewriteToken(P.PP, tok::semi, Written[Last].getEndLoc()));
  spliceTokens(Begin, Rewrite);

  Expr *Impl = nullptr;
  if (ParseImpl) {
    // The implementation is named, not called here: a consteval function
    // named outside an immediate invocation is no escaping reference.
    EnterExpressionEvaluationContext Named(
        P.Actions, Sema::ExpressionEvaluationContext::ImmediateFunctionContext);
    // A type is no function (not the start of a functional cast).
    if (P.Tok.isOneOf(tok::identifier, tok::coloncolon))
      P.TryAnnotateTypeOrScopeToken();
    bool NamesType = P.Tok.is(tok::annot_typename);
    if (NamesType)
      // Named as Sema names the macro declaration (name!).
      P.Diag(P.Tok, diag::err_ti_macro_decl_bad_impl)
          << IsOperator
          << (IsOperator || NoBang
                  ? Display
                  : Display.substr(0, Display.size() - 1) + "!'");
    ExprResult E = NamesType
                       ? ExprError()
                       : P.ParseCastExpression(CastParseKind::UnaryExprOnly);
    if (NamesType)
      P.ConsumeAnnotationToken();
    if (!(P.Tok.is(tok::semi) && P.Tok.getLocation() == EqLoc)) {
      if (E.isUsable())
        P.Diag(P.Tok, diag::err_ti_macro_decl_after_impl) << IsOperator
                                                           << Display;
      E = ExprError();
      while (!(P.Tok.is(tok::semi) && P.Tok.getLocation() == EqLoc) &&
             P.Tok.isNot(tok::eof))
        P.ConsumeAnyToken();
    }
    if (P.Tok.is(tok::semi))
      P.ConsumeToken();
    if (E.isUsable())
      Impl = E.get();
  }
  unsigned Form = IsOperator ? TIMacroAttr::OperatorForm
                  : NoBang   ? TIMacroAttr::NoBangForm
                  : Receiver ? TIMacroAttr::ReceiverForm
                             : TIMacroAttr::PlainForm;
  DS.setTIMacro(Form, Impl);
}

//===----------------------------------------------------------------------===//
// Deferred regions (T3-DEPMAC)
//===----------------------------------------------------------------------===//
//
// GCC "Macros in templates round 3", rule R1: every macro call written with
// '!' in a block of a templated function waits for the instantiation. The
// block-level statement that contains the call and everything after it up
// to the '}' of the innermost enclosing block is a deferred region: kept as
// tokens (an InjectedTokensStmt with fixed tokens) and parsed for each
// instantiation, where the template arguments are known and the calls are
// expanded as outside of a template. The '}' that closes the region is found
// without expanding anything (rule R5). Code before the region is parsed at
// the definition as usual.
//
// GCC finds the call by probing the statement (a parse that is taken back);
// here the tokens are scanned: an identifier, '>', '>>' or ':]' followed by
// '!' can start nothing but a macro call ('!=' is one token, and no postfix
// '!' exists). A '>' or ':]' with a '!' and a bracket after it that is not a
// call (a > !(b)) only makes the region start earlier, which is still
// correct code at the instantiation.

/// Whether the parser is in a block of a templated function: a function
/// template, a member function of a class template, a lambda or local class
/// in one of them, a generic lambda. An expansion statement in a function
/// that is not a template is not a template here (GCC).
static bool inTemplatedFunction(Sema &S) {
  DeclContext *DC = S.CurContext;
  while (DC && !DC->isFunctionOrMethod())
    DC = DC->getParent();
  return DC && DC->isDependentContext();
}

/// Whether the token \p I after the current one is the '!' of a macro call.
static bool isMacroCallBang(Parser &P, unsigned I) {
  if (I == 0 || !peekToken(P, I).is(tok::exclaim))
    return false;
  switch (peekToken(P, I - 1).getKind()) {
  case tok::identifier:
    return true;
  case tok::greater:
  case tok::greatergreater:
  case tok::r_splice:
  case tok::annot_splice:
    return closerOf(peekToken(P, I + 1).getKind()) != tok::unknown;
  default:
    return false;
  }
}

TokenInjectionParser::RegionScan TokenInjectionParser::scanRegionStart() {
  SourceManager &SM = P.PP.getSourceManager();
  if (NoMacroCallsUntil.isValid() &&
      SM.isBeforeInTranslationUnit(P.Tok.getLocation(), NoMacroCallsUntil))
    return RegionScan::None;
  // The open brackets; for a brace, whether it opens a block (after ')',
  // 'else', 'do', 'try', a label's ':', or at the start of the statement)
  // rather than a braced-init-list or a token sequence literal.
  struct Open {
    tok::TokenKind Kind;
    bool Block;
  };
  SmallVector<Open, 8> Stack;
  unsigned Blocks = 0;
  bool Ended = false;
  for (unsigned I = 0;; ++I) {
    const Token &T = peekToken(P, I);
    // A pragma's handler enters tokens when it is parsed, which it cannot
    // do with lookahead tokens after it: the scan stops before it (a call
    // after it is expanded where it is written).
    if (tok::isPragmaAnnotation(T.getKind()))
      return RegionScan::Later;
    switch (T.getKind()) {
    case tok::eof:
      return RegionScan::None;
    case tok::exclaim:
      if (isMacroCallBang(P, I))
        return Ended || Blocks ? RegionScan::Later : RegionScan::ThisStatement;
      break;
    case tok::caretcaret:
      // A token sequence literal ^^{ ... }: its tokens are not calls.
      if (peekToken(P, I + 1).is(tok::l_brace)) {
        unsigned Depth = 0;
        for (++I;; ++I) {
          const Token &L = peekToken(P, I);
          if (L.is(tok::eof))
            return RegionScan::None;
          if (L.is(tok::l_brace))
            ++Depth;
          else if (L.is(tok::r_brace) && --Depth == 0)
            break;
        }
      }
      break;
    case tok::l_paren:
      // (consteval { }) waits like a macro call (spec 2.6).
      if (peekToken(P, I + 1).is(tok::kw_consteval) &&
          peekToken(P, I + 2).is(tok::l_brace))
        return Ended || Blocks ? RegionScan::Later : RegionScan::ThisStatement;
      [[fallthrough]];
    case tok::l_square:
    case tok::l_splice:
      Stack.push_back({T.getKind(), false});
      break;
    case tok::l_brace: {
      bool Block =
          I == 0 || peekToken(P, I - 1).isOneOf(tok::r_paren, tok::kw_else,
                                                tok::kw_do, tok::kw_try,
                                                tok::colon);
      Stack.push_back({tok::l_brace, Block});
      Blocks += Block;
      break;
    }
    case tok::r_paren:
    case tok::r_square:
    case tok::r_splice:
      if (!Stack.empty() && Stack.back().Kind != tok::l_brace)
        Stack.pop_back();
      break;
    case tok::r_brace: {
      if (Stack.empty()) {
        // The end of the block: no call in it from here on.
        NoMacroCallsUntil = T.getLocation();
        return RegionScan::None;
      }
      while (!Stack.empty() && Stack.back().Kind != tok::l_brace)
        Stack.pop_back();
      if (Stack.empty())
        break;
      bool Block = Stack.back().Block;
      Blocks -= Block;
      Stack.pop_back();
      // A block statement ends with its '}' unless the statement goes on.
      if (Stack.empty() && Block &&
          !peekToken(P, I + 1).isOneOf(tok::kw_else, tok::kw_catch,
                                       tok::kw_while, tok::semi, tok::comma,
                                       tok::l_paren, tok::r_paren,
                                       tok::period, tok::arrow))
        Ended = true;
      break;
    }
    case tok::semi:
      if (Stack.empty() && !peekToken(P, I + 1).is(tok::kw_else))
        Ended = true;
      break;
    default:
      break;
    }
  }
}

bool TokenInjectionParser::onBlockStatementStart(Parser::StmtVector &Stmts,
                                                 bool InStmtExpr) {
  // Template code parsed at an instantiation is not deferred again: its
  // macro calls are decided with the known arguments (T3-DEPMAC).
  if (!(P.getLangOpts().ProcMacro || P.getLangOpts().TokenInjection) ||
      InStmtExpr || P.Tok.isOneOf(tok::r_brace, tok::eof) ||
      !inTemplatedFunction(P.Actions) ||
      P.Actions.TokenInjection().isParsingTemplateCode() ||
      scanRegionStart() != RegionScan::ThisStatement)
    return false;
  SourceLocation Begin = P.Tok.getLocation();
  InjectionSite Site = P.Actions.TokenInjection().captureWaitingSite(
      P.getCurScope(), P.Actions.CurContext, P.TemplateParameterDepth, Begin);
  CachedTokens Toks;
  P.ConsumeAndStoreUntil(tok::r_brace, Toks, /*StopAtSemi=*/false,
                         /*ConsumeFinalToken=*/false);
  if (Toks.empty())
    return false;
  SourceLocation End = Toks.back().getLastLoc();
  Stmts.push_back(P.Actions.TokenInjection().BuildInjectedTokensStmt(
      Site, /*Generator=*/nullptr,
      TokenSequence::create(P.Actions.Context, Toks), SourceRange(Begin, End),
      InjectedTokensForm::Statements));
  return true;
}

void TokenInjectionParser::onBlockStatementEnd(Parser::StmtVector &Stmts,
                                               unsigned First,
                                               SourceLocation Begin,
                                               bool InStmtExpr) {
  // After the statement: what define_outside of what it declared parsed.
  llvm::scope_exit AppendDefined([&] {
    Stmts.append(BlockStatements.begin(), BlockStatements.end());
    BlockStatements.clear();
  });
  SemaTokenInjection &TI = P.Actions.TokenInjection();
  // A decorated declaration of a templated function (spec 12.4): its
  // decorators run on each specialization, where it is instantiated, with
  // the names visible before it. A local class runs them at its own
  // instantiation, in that place too (define_outside into the block).
  if (P.Actions.CurContext->isDependentContext() && Begin.isValid()) {
    for (unsigned I = First, N = Stmts.size(); I != N; ++I) {
      auto *DS = dyn_cast<DeclStmt>(Stmts[I]);
      if (!DS || llvm::none_of(DS->decls(), [](const Decl *D) {
            const auto *A = D->getAttr<TIDecoratorsAttr>();
            return A && A->getPerSpecialization();
          }))
        continue;
      InjectionSite Site =
          TI.captureWaitingSite(P.getCurScope(), P.Actions.CurContext,
                                P.TemplateParameterDepth, Begin);
      // Not visible before it: what it declares, enumerators included.
      llvm::SmallPtrSet<const Decl *, 4> Declared(DS->decl_begin(),
                                                  DS->decl_end());
      for (const Decl *D : DS->decls())
        if (const auto *ED = dyn_cast<EnumDecl>(D))
          Declared.insert(ED->enumerator_begin(), ED->enumerator_end());
      for (InjectionSite::Frame &F : Site.Frames)
        llvm::erase_if(F.Decls,
                       [&](NamedDecl *D) { return Declared.contains(D); });
      Stmts[I] = TI.BuildInjectedTokensStmt(
          Site, DS, TokenSequence::createEmpty(P.Actions.Context),
          DS->getSourceRange(), InjectedTokensForm::Declaration);
    }
  }
  // As for regions: not in template code (its operators are decided at
  // once, selectKnownOperator) nor in a statement expression.
  if (!P.getLangOpts().ProcMacro || InStmtExpr || Begin.isInvalid() ||
      Stmts.size() <= First || !inTemplatedFunction(P.Actions) ||
      TI.isParsingTemplateCode() ||
      llvm::none_of(llvm::drop_begin(Stmts, First),
                    [&](Stmt *S) { return TI.hasDependentOperator(S); }))
    return;
  // The names visible before the statement: those at its end, except what
  // a declaration statement declared in the block.
  InjectionSite Site = TI.captureWaitingSite(
      P.getCurScope(), P.Actions.CurContext, P.TemplateParameterDepth, Begin);
  llvm::SmallPtrSet<const Decl *, 4> Declared;
  for (Stmt *S : llvm::drop_begin(Stmts, First))
    if (auto *DS = dyn_cast<DeclStmt>(S))
      Declared.insert(DS->decl_begin(), DS->decl_end());
  if (!Declared.empty())
    for (InjectionSite::Frame &F : Site.Frames)
      llvm::erase_if(F.Decls,
                     [&](NamedDecl *D) { return Declared.contains(D); });
  PendingOperatorMarks.push_back({&Stmts, First, Begin, std::move(Site)});
}

void TokenInjectionParser::onBlockEnd(Parser::StmtVector &Stmts,
                                      SourceLocation Close) {
  // The mark holds for the rest of the block it was found in, and no longer:
  // the order of locations says nothing about the tokens parsed later (the
  // members a decorator injected, whose bodies are parsed after those written
  // in the class).
  if (NoMacroCallsUntil == Close)
    NoMacroCallsUntil = SourceLocation();
  // Innermost block last: the marks of this block are at the end.
  while (!PendingOperatorMarks.empty() &&
         PendingOperatorMarks.back().Block == &Stmts) {
    PendingOperatorMark M = PendingOperatorMarks.pop_back_val();
    SmallVector<Token, 64> Toks;
    // Without the tokens (the block does not end with a '}'), no mark: an
    // operator macro selected at the instantiation is an error there.
    if (!P.Tok.is(tok::r_brace) || !getReceiverTokens(M.Begin, Close, Toks) ||
        Toks.empty())
      continue;
    Stmts.insert(Stmts.begin() + M.Index,
                 P.Actions.TokenInjection().BuildInjectedTokensStmt(
                     M.Site, /*Generator=*/nullptr,
                     TokenSequence::create(P.Actions.Context, Toks),
                     SourceRange(M.Begin, Toks.back().getLocation()),
                     InjectedTokensForm::OperatorMark));
  }
}
