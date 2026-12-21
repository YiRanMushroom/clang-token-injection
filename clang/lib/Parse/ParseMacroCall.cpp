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
// goes on with the expansion's first token. The call is evaluated once, at the
// first parse that reaches it, and the expansion stays in the token stream
// whatever a tentative parse around it decides.
//
// Without a bracket after the '!': name! whose name is a token sequence
// variable is replaced by the variable's value (with or without a bracket after
// it, which then stays); name! of a raw-token macro is name!(); any other name!
// is left to the parser. obj.name! is obj.name!().
//
// Expression macros: the name decides (SemaTokenInjection::
// ActOnMacroCall); their arguments are parsed in place as an expression-list,
// and the expansion is parsed as one expression, which replaces the call as
// an annotation token. Their declarations, 'consteval name!(params) = impl;'
// and 'consteval operator@(params) = impl;', are rewritten at the start of
// the decl-specifier-seq (rewriteMacroDeclaration).
//
// Explicit template arguments: name<args>!(...), also
// qualified and as obj.name<args>!(...), where the template argument list is
// found by counting brackets; an unqualified name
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
#include "llvm/ADT/SmallPtrSet.h"
#include "clang/Sema/EnterExpressionEvaluationContext.h"
#include "clang/Sema/DeclSpec.h"
#include "clang/Sema/ParsedTemplate.h"
#include "clang/Sema/SemaOpenEntity.h"
#include "clang/Sema/SemaTokenInjection.h"
#include "clang/AST/ConstevalProfiler.h"

using namespace clang;

void TokenInjectionParser::spliceTokens(Preprocessor::CurrentTokenMark Begin,
                                        ArrayRef<Token> Expansion) {
  // The preprocessor does not see these tokens again.
  SmallVector<Token, 32> Expanded;
  if (llvm::any_of(Expansion, [](const Token &T) {
        return T.is(tok::identifier) && !T.isExpandDisabled() &&
               T.getIdentifierInfo()->isTIPlainMacro();
      })) {
    Expanded.assign(Expansion.begin(), Expansion.end());
    expandPlainMacrosIn(Expanded);
    Expansion = Expanded;
  }
  // For editors: completion in a literal whose tokens are read here.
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

unsigned TokenInjectionParser::nestingDepth(SourceLocation Loc) const {
  const SourceManager &SM = P.PP.getSourceManager();
  unsigned Depth = 0;
  for (; Loc.isMacroID(); Loc = SM.getImmediateMacroCallerLoc(Loc)) {
    FileID F = SM.getFileID(Loc);
    if (auto It = InjectionDepths.find(F); It != InjectionDepths.end())
      return Depth + It->second;
    if (SM.isMacroArgExpansion(Loc))
      continue;
    SrcMgr::ExpansionKind K = SM.getSLocEntry(F).getExpansion().getKind();
    if (K == SrcMgr::ExpansionKind::MacroCall ||
        K == SrcMgr::ExpansionKind::Injection)
      ++Depth;
  }
  return Depth;
}

/// The token \p I tokens after the parser's current token (0: the current
/// token).
static bool isOpenBracket(const Token &T) {
  return T.isOneOf(tok::l_paren, tok::l_square, tok::l_brace);
}

static bool isCloseBracket(const Token &T) {
  return T.isOneOf(tok::r_paren, tok::r_square, tok::r_brace);
}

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
/// found by counting brackets, or a template-id
/// annotated already. (No other construct has an identifier followed by '!';
/// '!=' is one token.) If \p CheckTemplate, the name is the first token and
/// has a template argument list, it is not a call if it names a variable (a
/// < b > !(c) is a comparison; SemaTokenInjection::canBeMacroTemplateName).
/// The index of the token after the '>' that closes the template argument
/// list whose '<' is the \p I-th token, found by counting brackets; 0 if
/// there is none.
static unsigned afterTemplateArguments(Parser &P, unsigned I) {
  int Angles = 0;
  unsigned Depth = 0;
  for (;; ++I) {
    switch (peekToken(P, I).getKind()) {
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
        return 0;
      break;
    case tok::semi:
    case tok::eof:
      return 0;
    default:
      break;
    }
    if (Angles <= 0)
      break;
  }
  return Angles < 0 ? 0 : I + 1;
}

/// Whether a macro may be called \p Name! (or \p Name is a macro
/// declared without '!'): before the template argument list after \p Name
/// is looked for, which is a scan to the end of the expression when '<' is a
/// comparison.
static bool mayNameMacro(Parser &P, const IdentifierInfo *Name) {
  if (Name->isTIPlainMacro())
    return true;
  IdentifierTable &Table = P.getPreprocessor().getIdentifierTable();
  SmallString<32> Bang(Name->getName());
  Bang += '!';
  if (Table.find(Bang) != Table.end())
    return true;
  IdentifierInfoLookup *External = Table.getExternalIdentifierLookup();
  return External && External->get(Bang);
}

static std::optional<MacroCallShape> macroCallName(Parser &P, unsigned I,
                                                   bool Bracketless = false,
                                                   bool CheckTemplate = false,
                                                   bool RequireBang = true) {
  unsigned First = I;
  if (peekToken(P, I).isOneOf(tok::annot_cxxscope, tok::coloncolon))
    ++I;
  // The qualifier: names and template-ids (Base<T>::), each before a '::'.
  while (peekToken(P, I).is(tok::identifier)) {
    if (peekToken(P, I + 1).is(tok::coloncolon)) {
      I += 2;
      continue;
    }
    // A qualifier with template arguments names a template, not a variable;
    // the macro is a member of a class.
    const Token &Q = peekToken(P, I);
    SemaTokenInjection &TI = P.getActions().TokenInjection();
    unsigned After =
        peekToken(P, I + 1).is(tok::less) &&
                TI.mayHaveMacros(SemaTokenInjection::MemberMacros) &&
                TI.mayNameTemplate(P.getCurScope(), Q.getIdentifierInfo(),
                                   Q.getLocation())
            ? afterTemplateArguments(P, I + 1)
            : 0;
    if (!After || !peekToken(P, After).is(tok::coloncolon))
      break;
    I = After + 1;
  }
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
    if (RequireBang && !mayNameMacro(P, Name.getIdentifierInfo()))
      return std::nullopt;
    Shape.TemplateArgs = true;
    Shape.Bang = afterTemplateArguments(P, Shape.Bang);
    if (!Shape.Bang)
      return std::nullopt;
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

  /// The call after an '@' with its '!' left out: the bracket,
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

  /// Parses the call as parseFromName does and consumes it, without
  /// evaluating it.
  void skipFromName() {
    parseFromName();
    if (!KeepCurrent)
      P.ConsumeAnyToken();
  }

  /// A receiver call: the current token is the '.' or '->' after the
  /// receiver, which starts with the token at \p Start, and \p Object is
  /// the parsed receiver. Parses the call; if the receiver is valid,
  /// evaluates it into \p Exp (no tokens if it is erroneous) and returns
  /// true. An invalid receiver makes the call erroneous without evaluating
  /// it: the call is consumed and the result is false (one diagnostic, the
  /// receiver's).
  /// With \p OrMember, the call of obj.name(...) among the macros declared
  /// without '!' (MacroReceiver::OrMember).
  bool parseReceiverCall(SourceLocation Start, ExprResult Object,
                         SemaTokenInjection::MacroExpansion &Exp,
                         ArrayRef<Token> GivenReceiver = {},
                         bool OrMember = false);

  /// Evaluates the parsed call through SemaTokenInjection::ActOnMacroCall;
  /// no tokens if it is erroneous.
  SemaTokenInjection::MacroExpansion
  evaluate(const SemaTokenInjection::MacroReceiver *Receiver);

  /// Replaces the tokens from \p Begin through the call by the expansion
  /// \p Exp, or by what an erroneous call (no tokens) leaves at \p Site.
  void splice(Preprocessor::CurrentTokenMark Begin, MacroCallSite Site,
              const SemaTokenInjection::MacroExpansion &Exp);

  /// The receiver call at the start of a statement or declaration: finds the
  /// candidate '.' or '->' from the current token into \p SC (false if there is
  /// none).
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
  /// Whether the template arguments written in the call depend on a template
  /// parameter (name<T>!()).
  bool dependentTemplateArgs() const;
  /// Whether a name and ')' or ',' follow the call, as in a parameter.
  bool namesParameter() const;

  /// The parsed call depends on a template parameter: the expression that
  /// waits for the instantiation as the call's tokens, or an error
  /// (diagnosed).
  ExprResult waitingCall(MacroCallSite Site);
  /// A call that cannot wait: the error, diagnosed, that stands for it at
  /// \p Site.
  ExprResult failedWaitingCall(MacroCallSite Site);
  /// The call as written, for the expression that waits.
  InjectedTokensCall writtenCall() const;
  /// After the '.' or '->' of a receiver call: annotates the qualifier
  /// before the name, looked up as written; an erroneous one is skipped.
  void annotateReceiverCallQualifier();

  TokenInjectionParser &TIP;
  Parser &P;
  CXXScopeSpec SS;
  IdentifierInfo *Name = nullptr;
  SourceLocation NameLoc;
  /// The first token of the call after the receiver: the qualifier or the
  /// name.
  SourceLocation CallStart;
  /// The explicit template arguments of name<args>!.
  bool HasTemplateArgs = false;
  bool TemplateArgsInvalid = false;
  TemplateArgumentListInfo TemplateArgs;
  SmallVector<Token, 32> Args;
  SourceRange CallRange;
  bool Balanced = true;
  /// An unterminated argument takes the rest of the file; the
  /// call is then erroneous like any other.
  bool Unterminated = false;
  /// name! without a bracket after it: no arguments.
  bool Bracketless = false;
  /// See setImplicitBang().
  bool ImplicitBang = false;
  /// The current token after the call is not part of it: it follows the
  /// expansion (a call after '@' without '!' and without a bracket).
  bool KeepCurrent = false;
  /// With KeepCurrent: queue_resume_at removed the current token too.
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
  /// The result of this run is the call's (MacroCallResults), with what it
  /// skipped.
  bool KeepResult = false;
  unsigned ResultSkip = 0;
  /// The result of the call's run, when this read uses it.
  const MacroCallResult *Reused = nullptr;

  /// Whether \p R is the result of this call.
  bool sameCall(const MacroCallResult &R) const;
  /// The token sequences a run queued for the call's own place, with their
  /// sites.
  using QueuedList =
      SmallVector<std::pair<const TokenSequence *, SourceRange>, 1>;
  /// Appends to \p Expansion what the run \p Exp queued (or the reused run
  /// queued) for the call's place, at \p Depth; those that are part of its
  /// result also go into \p QueuedSeqs.
  void appendQueued(const SemaTokenInjection::MacroExpansion &Exp,
                    unsigned Depth, SmallVectorImpl<Token> &Expansion,
                    QueuedList &QueuedSeqs);
  /// Appends the expansion of the call's result \p Exp to \p Expansion:
  /// what it queued, then its tokens, relocated to the call, their copies'
  /// locations in \p CopyLocs.
  void appendResult(const SemaTokenInjection::MacroExpansion &Exp,
                    SmallVectorImpl<Token> &Expansion, QueuedList &QueuedSeqs,
                    SmallVectorImpl<SourceLocation> &CopyLocs);
  /// What an erroneous or waiting call (\p Value) leaves at \p Site, so that
  /// the error does not cascade; none at a declaration's place.
  std::optional<Token> errorPlaceholder(MacroCallSite Site,
                                        ExprResult Value) const;
  /// The result of an earlier run of this call, into \p Exp, with the
  /// tokens that run skipped dropped here too; false if there is none.
  bool reuseEarlierResult(SemaTokenInjection::MacroExpansion &Exp);
  /// The argument parser ActOnMacroCall calls (MacroArgumentParser): parses
  /// the first \p Limit arguments for their types into \p Out; \p More: some
  /// are left; \p ImplArgs: the arguments the implementation receives.
  bool parseArgumentsForTypes(unsigned Limit, SmallVectorImpl<Expr *> &Out,
                              bool &More, SmallVectorImpl<Token> &ImplArgs);
  /// The arguments parsed one by one, at the commas outside brackets, up to
  /// \p Limit into \p Out (\p AllClean: none erroneous); where the rest
  /// begins.
  size_t parseArgumentPieces(unsigned Limit, SmallVectorImpl<Expr *> &Out,
                             bool &AllClean);
  /// Drops the \p Skip tokens of the call's input \p Input that
  /// queue_resume_at removed.
  void dropSkippedInput(unsigned Skip, const InputSession &Input);
  /// The template specialization being instantiated, if any.
  const Decl *instantiation() const {
    return P.Actions.CodeSynthesisContexts.empty()
               ? nullptr
               : P.Actions.CodeSynthesisContexts.back().Entity;
  }
  std::pair<SourceLocation::UIntTy, SourceLocation::UIntTy> placeKey() const {
    return {NameLoc.getRawEncoding(), CallRange.getEnd().getRawEncoding()};
  }
};

/// Whether \p A and \p B are the same token of a call read again: location,
/// kind and spelling (the tokens of one ^^{ } have the same locations at each
/// call of its implementation). A literal's spelling is where its location
/// says: the literal data of a token kept from an earlier read may be gone.
static bool sameCallToken(const Token &A, const Token &B) {
  if (A.getLocation() != B.getLocation() || A.getKind() != B.getKind() ||
      A.getLength() != B.getLength())
    return false;
  if (A.isAnnotation())
    return A.getAnnotationValue() == B.getAnnotationValue();
  if (A.isLiteral())
    return true;
  return A.getIdentifierInfo() == B.getIdentifierInfo();
}

bool TokenInjectionParser::MacroCallParser::sameCall(
    const MacroCallResult &R) const {
  return R.Instantiation == instantiation() &&
         R.PackIndex == P.Actions.TokenInjection().templateCodePackIndex() &&
         R.Args.size() == Args.size() &&
         llvm::equal(R.Args, Args, sameCallToken) &&
         R.Receiver.size() == ReceiverTokens.size() &&
         llvm::equal(R.Receiver, ReceiverTokens, sameCallToken);
}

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
  // A call without '!' and without a '(' after the name, of macros that
  // choose among their declarations, comes as name! followed by an empty
  // group at the name's own place (expandPlainMacro): no arguments.
  if (P.NextToken().is(tok::l_paren) &&
      P.NextToken().getLocation() == NameLoc) {
    P.ConsumeToken(); // '!'
    P.ConsumeAnyToken();
    Bracketless = true;
    CallRange = SourceRange(NameLoc, NameLoc);
    return;
  }
  // name! without a bracket after it is name!(); the '!' is the last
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
    appendArgumentToken(Args, EntityLoc);
    P.ConsumeAnyToken();
  }
  return Balanced;
}

void TokenInjectionParser::appendArgumentToken(SmallVectorImpl<Token> &Out,
                                               SourceLocation &EntityLoc) {
  // A token of the parse cache: the tokens it stands for.
  if (P.Tok.is(tok::annot_ti_parsed_operand)) {
    ArrayRef<Token> Toks = getParsedOperandTokens(P.Tok);
    Out.append(Toks.begin(), Toks.end());
  } else if (const Token *Entity = findInjectedEntityToken(P.Tok)) {
    // An entity token of injected tokens was materialized as the splice
    // '[: r :]' (or a type name) for the parser, with every token at its
    // location; the macro receives the entity token, one token.
    if (EntityLoc != Entity->getLocation())
      Out.push_back(*Entity);
    EntityLoc = Entity->getLocation();
  } else {
    Out.push_back(P.Tok);
  }
}

/// Whether \p T may end a unit of a receiver chain: a name, 'this', a
/// literal, an annotation or a closing bracket.
static bool isReceiverUnitEnd(const Token &T) {
  return T.isOneOf(tok::identifier, tok::kw_this, tok::r_paren, tok::r_square,
                   tok::r_brace) ||
         T.isLiteral() || T.isAnnotation();
}

/// The start of the unit of a receiver chain that ends before \p End in
/// \p Toks: one token, or a bracket group (0 if it is not closed); \p Group:
/// it is a '(' or '[' group, which may follow the unit before it directly (a
/// call, a subscript).
static size_t receiverUnitStart(ArrayRef<Token> Toks, size_t End, bool &Group) {
  const Token &T = Toks[End - 1];
  Group = false;
  if (!isCloseBracket(T))
    return End - 1;
  unsigned Depth = 0;
  for (size_t I = End; I--;) {
    if (isCloseBracket(Toks[I]))
      ++Depth;
    else if (isOpenBracket(Toks[I]) && --Depth == 0) {
      Group = !T.is(tok::r_brace);
      return I;
    }
  }
  return 0;
}

/// The receiver of a receiver call written at the end of \p Toks (before
/// its '.' or '->'), for tokens that are not parsed: the postfix chain of
/// names, '::', 'this', literals and bracket groups joined by '.', '->' and
/// '::' (a '(' or '[' group may follow the unit before it directly). Returns
/// the index of its first token, or Toks.size() if there is none.
static size_t receiverChainStart(ArrayRef<Token> Toks) {
  size_t B = Toks.size();
  if (!B || !isReceiverUnitEnd(Toks[B - 1]))
    return Toks.size();
  bool Group = false;
  B = receiverUnitStart(Toks, B, Group);
  while (B) {
    const Token &T = Toks[B - 1];
    if (Group && isReceiverUnitEnd(T)) {
      B = receiverUnitStart(Toks, B, Group);
      continue;
    }
    // '.', '->' or '::' (and 'template' after it) joins a unit before it; a
    // '::' before nothing else begins the chain.
    size_t Save = B;
    if (T.is(tok::kw_template))
      --B;
    if (!B || !Toks[B - 1].isOneOf(tok::period, tok::arrow, tok::coloncolon)) {
      B = Save;
      break;
    }
    --B;
    if (B && isReceiverUnitEnd(Toks[B - 1])) {
      B = receiverUnitStart(Toks, B, Group);
      continue;
    }
    if (!Toks[B].is(tok::coloncolon))
      B = Save;
    break;
  }
  return B;
}

void TokenInjectionParser::expandCallsIn(SmallVectorImpl<Token> &Toks,
                                         SourceLocation Loc) {
  const MacroCallSite Site = MacroCallSite::CastExpression;
  // Only tokens that can be part of a call.
  if (llvm::none_of(Toks, [](const Token &T) {
        return T.is(tok::exclaim) ||
               (T.is(tok::identifier) &&
                T.getIdentifierInfo()->isTIPlainMacro());
      }))
    return;
  SmallVector<Token, 32> Out;
  SourceLocation EntityLoc;
  scanInPlace(Toks, Loc, [&] {
    {
      // r.name!(...): the receiver is the chain before the '.' or '->'.
      if (P.Tok.isOneOf(tok::period, tok::arrow)) {
        unsigned I = P.GetLookAheadToken(1).is(tok::kw_template) ? 2 : 1;
        // A call the parser ran: its receiver began where the parser found
        // it; else the chain before the '.'.
        size_t B = receiverChainStart(Out);
        if (auto It = ReceiverStarts.find(P.Tok.getLocation().getRawEncoding());
            It != ReceiverStarts.end())
          for (size_t J = Out.size(); J--;)
            if (Out[J].getLocation() == It->second) {
              B = J;
              break;
            }
        if (B != Out.size() && macroCallName(P, I, /*Bracketless=*/true)) {
          SmallVector<Token, 16> Chain(Out.begin() + B, Out.end());
          Out.resize(B);
          ExprResult Object = parseForType(Chain, Loc);
          Preprocessor::CurrentTokenMark Begin = P.PP.markCurrentToken(P.Tok);
          MacroCallParser Call(*this);
          SemaTokenInjection::MacroExpansion Exp;
          if (Call.parseReceiverCall(Chain.front().getLocation(), Object, Exp,
                                     Chain))
            Call.splice(Begin, Site, Exp);
          return;
        }
      }
      if (splicePlainMacroCall(Site) || spliceRawMacroCall(Site))
        return;
      appendArgumentToken(Out, EntityLoc);
      P.ConsumeAnyToken();
    }
  });
  Toks.assign(Out.begin(), Out.end());
}

ExprResult TokenInjectionParser::parseForType(ArrayRef<Token> Toks,
                                              SourceLocation Loc) {
  // Only the type matters: an unevaluated operand, analysed tentatively.
  Sema::TentativeAnalysisScope Tentative(P.Actions);
  EnterExpressionEvaluationContext Unevaluated(
      P.Actions, Sema::ExpressionEvaluationContext::Unevaluated);
  DiagnosticsEngine &Diags = P.PP.getDiagnostics();
  bool Suppressed = Diags.getSuppressAllDiagnostics();
  Diags.setSuppressAllDiagnostics(true);
  llvm::scope_exit Restore([&] { Diags.setSuppressAllDiagnostics(Suppressed); });
  ExprResult E;
  if (!parseInPlace(Toks, Loc, &E, /*List=*/nullptr) || !E.isUsable() ||
      E.get()->containsErrors())
    return ExprError();
  return E;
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

unsigned TokenInjectionParser::callEndAt(unsigned I) {
  unsigned Open;
  if (peekToken(P, I).is(tok::l_paren) &&
      peekToken(P, I + 1).is(tok::kw_consteval) &&
      peekToken(P, I + 2).is(tok::l_brace)) {
    Open = I;
  } else {
    std::optional<MacroCallShape> Shape =
        macroCallName(P, I, /*Bracketless=*/true, /*CheckTemplate=*/true);
    if (!Shape)
      return 0;
    Open = Shape->Bang + 1;
    if (closerOf(peekToken(P, Open).getKind()) == tok::unknown)
      return Shape->Bang;
  }
  unsigned Depth = 0;
  for (unsigned K = Open;; ++K) {
    const Token &T = peekToken(P, K);
    if (T.is(tok::eof))
      return 0;
    if (T.isOneOf(tok::l_paren, tok::l_square, tok::l_brace))
      ++Depth;
    else if (T.isOneOf(tok::r_paren, tok::r_square, tok::r_brace) &&
             --Depth == 0)
      return K;
  }
}

bool TokenInjectionParser::MacroCallParser::tooDeep() {
  unsigned Max = P.getLangOpts().ExpansionDepth;
  if (!Max || TIP.nestingDepth(NameLoc) < Max)
    return false;
  P.Diag(NameLoc, diag::err_ti_expansion_depth) << Max;
  return true;
}

std::string TokenInjectionParser::MacroCallParser::diagName() const {
  return ("'" + Name->getName() + "!'").str();
}

ExprResult
TokenInjectionParser::MacroCallParser::failedWaitingCall(MacroCallSite Site) {
  // An error is an expression that contains errors, of no type, so that what
  // it stands in (a deduced return type) is not taken as 'void'; it holds
  // the arguments, so that a pack among them is still expanded. Where a type
  // is read, it is an invalid expression, as for any erroneous call.
  P.Diag(NameLoc, diag::err_ti_macro_expr_dependent)
      << diagName() << dependentTemplateArgs();
  if (Site == MacroCallSite::DeclSpecifier ||
      Site == MacroCallSite::DeclSpecifierScan)
    return ExprError();
  return P.Actions.CreateRecoveryExpr(NameLoc, P.Tok.getLocation(), Operands);
}

InjectedTokensCall TokenInjectionParser::MacroCallParser::writtenCall() const {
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
  return Call;
}

ExprResult
TokenInjectionParser::MacroCallParser::waitingCall(MacroCallSite Site) {
  // In a template only an operator expression waits for the instantiation.
  // A macro call that cannot be expanded where it is read (a written type
  // meets an argument or a receiver whose type depends on a template
  // parameter, a macro template whose template arguments depend on one) is
  // ill-formed. In template code read at an instantiation
  // (-fexperimental-macro-support) no call the user writes waits; two that
  // are read there before their types are known are kept as their tokens as
  // written and parsed again when they are (InjectedTokensExpr): the pattern
  // of a pack expansion with no element, never expanded, and a member macro
  // whose implementation is a member of the class whose member list is
  // being read, in a member initializer (the read copy is instantiated as
  // usual, where the call is expanded for the specialization). A receiver
  // call keeps its receiver as written and the '.' or '->' in front of the
  // call (the whole postfix-expression is replaced).
  if (!P.Actions.TokenInjection().isParsingTemplateCode())
    return failedWaitingCall(Site);
  SmallVector<Token, 32> Toks(ReceiverTokens.begin(), ReceiverTokens.end());
  Toks.append(ReceiverOps.begin(), ReceiverOps.end());
  size_t Kept = Toks.size();
  if (Unterminated || Site == MacroCallSite::Declaration ||
      Site == MacroCallSite::MemberDeclaration ||
      Site == MacroCallSite::Enumerator || Site == MacroCallSite::Name ||
      !TIP.getReceiverTokens(CallStart, P.NextToken().getLocation(), Toks) ||
      Toks.size() == Kept || Toks.back().getLocation() != P.Tok.getLocation())
    return failedWaitingCall(Site);
  SourceLocation Start = Toks.front().getLocation();
  InjectionSite At = P.Actions.TokenInjection().captureWaitingSite(
      P.getCurScope(), P.Actions.CurContext, P.TemplateParameterDepth, Start);
  // The call as written, for its mangling (a spliced macro is not
  // described).
  return P.Actions.TokenInjection().BuildInjectedTokensExpr(
      At, TokenSequence::create(P.Actions.Context, Toks),
      SourceRange(Start, P.Tok.getLocation()), Operands, writtenCall());
}

bool TokenInjectionParser::MacroCallParser::namesParameter() const {
  // The call's closing bracket may be the current token.
  unsigned I = P.Tok.getLocation() == CallRange.getEnd() ? 1 : 0;
  return P.GetLookAheadToken(I).is(tok::identifier) &&
         P.GetLookAheadToken(I + 1).isOneOf(tok::r_paren, tok::comma);
}

bool TokenInjectionParser::MacroCallParser::dependentTemplateArgs() const {
  return HasTemplateArgs &&
         llvm::any_of(TemplateArgs.arguments(), [](const TemplateArgumentLoc &A) {
           return A.getArgument().isDependent();
         });
}

bool TokenInjectionParser::MacroCallParser::reuseEarlierResult(
    SemaTokenInjection::MacroExpansion &Exp) {
  auto It = TIP.MacroCallResults.find(placeKey());
  if (It == TIP.MacroCallResults.end())
    return false;
  auto R = llvm::find_if(It->second,
                         [&](const MacroCallResult &R) { return sameCall(R); });
  if (R == It->second.end())
    return false;
  Reused = &*R;
  // What the run skipped, of the tokens after the call here.
  if (unsigned Skip = Reused->Skip) {
    TIP.beginInput(InputMode::AfterCurrent, NameLoc);
    TokenInjectionParser::InputSession &S = TIP.InputSessions.back();
    TIP.fillInput(S, Skip - 1);
    Skip = std::min<unsigned>(Skip, S.End ? *S.End : S.Read.size());
    auto [Unused, Input] = TIP.endInput(/*Block=*/nullptr);
    P.PP.eraseUnreadCachedTokens(Skip);
    TIP.expandPeekedPlainMacros(Input, Skip);
  }
  Exp.Tokens = Reused->Tokens;
  Exp.IsExpression = Reused->IsExpression;
  return true;
}

/// Whether each of \p Es was parsed without errors.
static bool isClean(ArrayRef<Expr *> Es) {
  return llvm::none_of(Es,
                       [](const Expr *E) { return !E || E->containsErrors(); });
}

size_t TokenInjectionParser::MacroCallParser::parseArgumentPieces(
    unsigned Limit, SmallVectorImpl<Expr *> &Out, bool &AllClean) {
  size_t RestBegin = Args.size();
  ASTContext &Ctx = P.Actions.Context;
  unsigned Begin = 0, Depth = 0;
  for (unsigned I = 0, N = Args.size(); I <= N; ++I) {
    if (I != N) {
      const Token &T = Args[I];
      if (isOpenBracket(T))
        ++Depth;
      else if (isCloseBracket(T))
        Depth -= Depth != 0;
      if (Depth || T.isNot(tok::comma))
        continue;
      if (Out.size() + 1 == Limit) {
        RestBegin = I;
        N = I;
      }
    }
    ArrayRef<Token> Piece = ArrayRef<Token>(Args).slice(Begin, I - Begin);
    SourceLocation Loc =
        Piece.empty() ? (I != Args.size() ? Args[I].getLocation() : NameLoc)
                      : Piece.front().getLocation();
    SmallVector<Expr *, 1> One;
    Expr *E = nullptr;
    if (!Piece.empty() &&
        TIP.parseInPlace(Piece, NameLoc, /*One=*/nullptr, &One, /*Runs=*/{}) &&
        One.size() == 1 && isClean(One)) {
      E = One.front();
    } else {
      E = new (Ctx) OpaqueValueExpr(Loc, Ctx.VoidTy, VK_PRValue);
      AllClean = false;
    }
    Out.push_back(E);
    Begin = I + 1;
    if (I == N)
      break;
  }
  return RestBegin;
}

bool TokenInjectionParser::MacroCallParser::parseArgumentsForTypes(
    unsigned Limit, SmallVectorImpl<Expr *> &Out, bool &More,
    SmallVectorImpl<Token> &ImplArgs) {
  More = false;
  ImplArgs.assign(Args.begin(), Args.end());
  if (Args.empty())
    return true;
  // No argument is looked at.
  if (Limit == 0) {
    More = true;
    return true;
  }
  size_t RestBegin = Args.size();
  bool AllClean = true;
  {
    // Only the types matter: an unevaluated operand, analysed tentatively
    // (no diagnostics, no typo correction). The expressions are not reused
    // for the expansion, which is parsed where it is put; the macro calls in
    // them run here for good.
    Sema::TentativeAnalysisScope Tentative(P.Actions);
    EnterExpressionEvaluationContext Unevaluated(
        P.Actions, Sema::ExpressionEvaluationContext::Unevaluated);
    DiagnosticsEngine &Diags = P.PP.getDiagnostics();
    bool Suppressed = Diags.getSuppressAllDiagnostics();
    Diags.setSuppressAllDiagnostics(true);
    llvm::scope_exit Restore(
        [&] { Diags.setSuppressAllDiagnostics(Suppressed); });
    if (!TIP.TypeReads++)
      TIP.SuppressedBeforeTypeReads = Suppressed;
    llvm::scope_exit EndRead([&] { --TIP.TypeReads; });
    // The first Limit arguments as an expression-list (so that a comma in a
    // template argument list stays inside its argument), else piece by
    // piece; an argument that is no expression is an invalid argument of
    // type void, which nothing with a written type accepts.
    SmallVector<Expr *, 4> List;
    if (TIP.parseArgumentsInPlace(Args, NameLoc, Limit, List, RestBegin) &&
        isClean(List))
      Out.append(List.begin(), List.end());
    else
      RestBegin = parseArgumentPieces(Limit, Out, AllClean);
    Operands.append(Out.begin(), Out.end());
    ArgsParsed = true;
  }
  More = RestBegin < Args.size();
  // The implementation receives the analyzed arguments with their macro
  // calls replaced by their results, and the rest as written.
  if (AllClean) {
    SmallVector<Token, 32> Analyzed(Args.begin(), Args.begin() + RestBegin);
    TIP.expandCallsIn(Analyzed, NameLoc);
    ImplArgs.assign(Analyzed.begin(), Analyzed.end());
    ImplArgs.append(Args.begin() + RestBegin, Args.end());
  }
  return true;
}

void TokenInjectionParser::MacroCallParser::dropSkippedInput(
    unsigned Skip, const InputSession &Input) {
  // The current token is the first of the input after a call without
  // brackets: the splice leaves it out.
  if (Skip && KeepCurrent) {
    DropCurrent = true;
    P.PP.eraseUnreadCachedTokens(Skip - 1);
  } else if (Skip) {
    P.PP.eraseUnreadCachedTokens(Skip);
  }
  TIP.expandPeekedPlainMacros(Input, Skip);
}

SemaTokenInjection::MacroExpansion
TokenInjectionParser::MacroCallParser::evaluate(
    const SemaTokenInjection::MacroReceiver *Receiver) {
  // An invalid qualifier or template argument list has been diagnosed.
  if (!Balanced || Unterminated || SS.isInvalid() || TemplateArgsInvalid ||
      tooDeep())
    return {};
  // A call runs once; a later read, or a copy, uses its result. Only a call
  // with brackets (not one whose current token follows it).
  bool Plain = !Bracketless && !KeepCurrent && NameLoc.isValid() &&
               CallRange.getEnd().isValid();
  SemaTokenInjection::MacroExpansion Exp;
  if (Plain && reuseEarlierResult(Exp))
    return Exp;
  // The tokens after the call are its input; what queue_resume_at removes is
  // not read again.
  TIP.beginInput(KeepCurrent ? InputMode::AtCurrent : InputMode::AfterCurrent,
                 NameLoc);
  // In a read for types the call runs for good: its diagnostics are
  // reported.
  std::optional<Sema::NonSFINAEContext> Reported;
  DiagnosticsEngine &Diags = P.PP.getDiagnostics();
  bool WasSuppressed = Diags.getSuppressAllDiagnostics();
  if (TIP.TypeReads) {
    Reported.emplace(P.Actions);
    Diags.setSuppressAllDiagnostics(TIP.SuppressedBeforeTypeReads);
  }
  llvm::scope_exit Unreported(
      [&] { Diags.setSuppressAllDiagnostics(WasSuppressed); });
  // The arguments, split at the commas outside of brackets, are parsed as
  // expressions only to find their types, without diagnostics; one that is
  // no expression is an invalid argument of type void, which only '...'
  // accepts.
  Exp = P.Actions.TokenInjection().ActOnMacroCall(
      P.getCurScope(), SS, Name, NameLoc,
      HasTemplateArgs ? &TemplateArgs : nullptr, Receiver, Args, Bracketless,
      CallRange,
      [&](unsigned Limit, SmallVectorImpl<Expr *> &Out, bool &More,
          SmallVectorImpl<Token> &ImplArgs) {
        return parseArgumentsForTypes(Limit, Out, More, ImplArgs);
      });
  auto [Skip, Input] = TIP.endInput(Exp.Block);
  KeepResult = Plain && !Exp.Dependent;
  ResultSkip = Skip;
  dropSkippedInput(Skip, Input);
  return Exp;
}

void TokenInjectionParser::MacroCallParser::annotateReceiverCallQualifier() {
  // A qualifier is looked up as written, not in the class of the object.
  auto AtName = [&] {
    return P.Tok.isOneOf(tok::annot_template_id, tok::l_splice,
                         tok::annot_splice) ||
           (P.Tok.is(tok::identifier) && P.NextToken().isNot(tok::coloncolon));
  };
  if (AtName())
    return;
  if (P.Tok.isNot(tok::annot_cxxscope))
    P.TryAnnotateCXXScopeToken();
  // An erroneous qualifier that was not annotated: skip it.
  while (P.Tok.isOneOf(tok::coloncolon, tok::annot_cxxscope, tok::identifier) &&
         !AtName() &&
         !(P.Tok.is(tok::annot_cxxscope) &&
           P.NextToken().isOneOf(tok::identifier, tok::annot_template_id))) {
    SS.SetInvalid(P.Tok.getLocation());
    P.ConsumeAnyToken();
  }
}

bool TokenInjectionParser::MacroCallParser::parseReceiverCall(
    SourceLocation Start, ExprResult Object,
    SemaTokenInjection::MacroExpansion &Exp, ArrayRef<Token> GivenReceiver,
    bool OrMember) {
  Exp = {};
  bool IsArrow = P.Tok.is(tok::arrow);
  // A receiver in tokens that are not parsed (expandCallsIn()) is given; its
  // parse is only for its type and stands for nothing in the expansion.
  bool Given = !GivenReceiver.empty();
  if (!Given)
    TIP.ReceiverStarts[P.Tok.getLocation().getRawEncoding()] = Start;
  ReceiverTokens.assign(GivenReceiver.begin(), GivenReceiver.end());
  bool HaveTokens =
      Given ||
      TIP.getReceiverTokens(Start, P.Tok.getLocation(), ReceiverTokens);
  ReceiverOps.push_back(P.Tok);
  P.ConsumeToken(); // '.' or '->'
  // 'template' is skipped (obj.template name!(...) is obj.name!(...)).
  if (P.Tok.is(tok::kw_template)) {
    ReceiverOps.push_back(P.Tok);
    P.ConsumeToken();
  }
  annotateReceiverCallQualifier();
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
  Receiver.IsArrow = IsArrow;
  Receiver.OrMember = OrMember;
  Operands.push_back(Object.get());
  // The calls in the receiver are replaced by their results first.
  if (!Given)
    TIP.expandCallsIn(ReceiverTokens, Start);
  Receiver.Tokens = ReceiverTokens;
  Receiver.Object = Object.get();
  if (!Given)
    noteParsedPiece(Pieces, ReceiverTokens, Object.get());
  Exp = evaluate(&Receiver);
  return true;
}

void TokenInjectionParser::MacroCallParser::appendQueued(
    const SemaTokenInjection::MacroExpansion &Exp, unsigned Depth,
    SmallVectorImpl<Token> &Expansion, QueuedList &QueuedSeqs) {
  if (Exp.Block) {
    sema::EffectJournal &J = P.Actions.TokenInjection().getEffectJournal();
    for (const sema::PendingInjection &E : J.takePendingInjections(Exp.Block)) {
      // Into another scope: an effect of the run, which happens once, not
      // part of its result.
      if (!E.Target)
        QueuedSeqs.push_back({E.Seq, E.Site});
      SmallVector<Token, 32> Toks;
      if (TIP.beginInjection(E.Target, E.Seq, E.Site, Toks,
                             SrcMgr::ExpansionKind::Injection, Depth,
                             E.Call.getBegin()))
        Expansion.append(Toks.begin(), Toks.end());
    }
  }
  if (!Reused)
    return;
  for (const auto &[QSeq, QSite] : Reused->Queued) {
    SmallVector<Token, 32> Toks;
    if (TIP.beginInjection(/*Target=*/nullptr, QSeq, QSite, Toks,
                           SrcMgr::ExpansionKind::Injection, Depth))
      Expansion.append(Toks.begin(), Toks.end());
  }
}

void TokenInjectionParser::MacroCallParser::appendResult(
    const SemaTokenInjection::MacroExpansion &Exp,
    SmallVectorImpl<Token> &Expansion, QueuedList &QueuedSeqs,
    SmallVectorImpl<SourceLocation> &CopyLocs) {
  // What the implementation queued is one level deeper than the call
  // (-fexpansion-depth), and what it queued itself comes first.
  appendQueued(Exp, TIP.nestingDepth(NameLoc) + 1, Expansion, QueuedSeqs);
  size_t Queued = Expansion.size();
  Expansion.append(Exp.Tokens->tokens().begin(), Exp.Tokens->tokens().end());
  SmallVector<ParsedRun, 4> Runs;
  findParsedRuns(Expansion, Queued, Pieces, Runs);
  MutableArrayRef<Token> Own =
      MutableArrayRef<Token>(Expansion).drop_front(Queued);
  P.PP.relocateInjectedTokens(Own, CallRange, SrcMgr::ExpansionKind::MacroCall);
  TIP.separateCopies(Own, CallRange,
                     Reused ? ArrayRef<SourceLocation>(Reused->CopyLocs)
                            : ArrayRef<SourceLocation>(),
                     CopyLocs);
  // A macro declared without '!' called with '!': its own name is not a
  // call again, as in a call without '!'.
  PlainMacroNames Active;
  if (Exp.Plain)
    Active = TIP.notePlainExpansion(Name, NameLoc, Own);
  TIP.prepareInjectedTokens(Expansion, Runs);
  disablePlainMacros(Expansion, Active);
  // The stream goes on after the last replaced token (receiver tokens).
  if (TIP.ReceiverSitesActive && !TIP.InjectedLog.empty())
    TIP.InjectedLog.back().ReplacedEnd = P.Tok.getLocation();
}

std::optional<Token> TokenInjectionParser::MacroCallParser::errorPlaceholder(
    MacroCallSite Site, ExprResult Value) const {
  // An annotation token over the call.
  auto Annotation = [&](tok::TokenKind K) {
    Token T;
    T.startToken();
    T.setKind(K);
    T.setLocation(NameLoc);
    T.setAnnotationEndLoc(CallRange.getEnd());
    return T;
  };
  // Where a type is read, an erroneous call is 'int', as for an invalid type
  // specifier, so that the error does not cascade (an expression there would
  // make a declarator of a function a variable). Where the parser only tries
  // whether a declaration starts, only before a name and ')' or ',', as in a
  // parameter.
  if (Value.isInvalid() &&
      (Site == MacroCallSite::DeclSpecifier ||
       (Site == MacroCallSite::DeclSpecifierScan && namesParameter()))) {
    Token Placeholder = Annotation(tok::annot_typename);
    Parser::setTypeAnnotation(Placeholder,
                              ParsedType::make(P.Actions.Context.IntTy));
    return Placeholder;
  }
  // Where an expression can stand, an erroneous call is an invalid one, so
  // that the error does not cascade.
  if (Site == MacroCallSite::Declaration ||
      Site == MacroCallSite::MemberDeclaration ||
      Site == MacroCallSite::Enumerator || Site == MacroCallSite::Name)
    return std::nullopt;
  Token Placeholder = Annotation(tok::annot_primary_expr);
  Parser::setExprAnnotation(Placeholder, Value);
  return Placeholder;
}

void TokenInjectionParser::MacroCallParser::splice(
    Preprocessor::CurrentTokenMark Begin, MacroCallSite Site,
    const SemaTokenInjection::MacroExpansion &Exp) {
  SmallVector<Token, 32> Expansion;
  QueuedList QueuedSeqs;
  SmallVector<SourceLocation, 0> CopyLocs;
  // A call that waits for the instantiation stands where it is written as
  // one expression, like an erroneous one.
  ExprResult Value = ExprError();
  if (Exp.Dependent)
    Value = waitingCall(Site);
  if (Exp.Tokens)
    appendResult(Exp, Expansion, QueuedSeqs, CopyLocs);
  else if (std::optional<Token> Placeholder = errorPlaceholder(Site, Value))
    Expansion.push_back(*Placeholder);
  // The end of the file is not part of the call: it follows the expansion.
  if (Unterminated || (KeepCurrent && !DropCurrent))
    Expansion.push_back(P.Tok);
  if (KeepResult)
    TIP.MacroCallResults[placeKey()].push_back(
        {instantiation(), P.Actions.TokenInjection().templateCodePackIndex(),
         SmallVector<Token, 8>(Args.begin(), Args.end()),
         SmallVector<Token, 4>(ReceiverTokens.begin(), ReceiverTokens.end()),
         ResultSkip, std::move(QueuedSeqs), Exp.Tokens, Exp.IsExpression,
         std::move(CopyLocs)});
  TIP.spliceTokens(Begin, Expansion);
}

bool TokenInjectionParser::spliceRawMacroCall(MacroCallSite Site) {
  // The shape [::] (identifier ::)* name ! [bracket], the qualifier possibly
  // annotated already, the name possibly with template arguments. The common
  // case costs one lookahead.
  if (P.Tok.is(tok::identifier) &&
      ((P.Tok.getFlag(Token::NoCallSuffix) && P.Tok.getLocation().isFileID()) ||
       !P.NextToken().isOneOf(tok::exclaim, tok::coloncolon, tok::less)))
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
  // call, and so is [: M :]!.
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
  Call.splice(Begin, Site, Call.evaluate(/*Receiver=*/nullptr));
  return true;
}

bool TokenInjectionParser::decoratorMacroAhead() {
  return macroCallName(P, 0, /*Bracketless=*/true) || namesDecoratorMacro();
}

void TokenInjectionParser::skipDecoratorMacro() {
  std::optional<MacroCallShape> Shape =
      macroCallName(P, 0, /*Bracketless=*/true);
  if (Shape && Shape->Name != 0 && P.Tok.isNot(tok::annot_cxxscope))
    P.TryAnnotateCXXScopeToken();
  MacroCallParser Call(*this);
  if (!Shape)
    Call.setImplicitBang();
  Call.skipFromName();
}

bool TokenInjectionParser::spliceDecoratorMacro() {
  // Written with '!': an ordinary macro call.
  if (macroCallName(P, 0, /*Bracketless=*/true))
    return spliceRawMacroCall(MacroCallSite::Declaration);
  if (!namesDecoratorMacro())
    return false;
  MacroCallParser Call(*this);
  Call.setImplicitBang();
  Preprocessor::CurrentTokenMark Begin = P.PP.markCurrentToken(P.Tok);
  Call.parseFromName();
  Call.splice(Begin, MacroCallSite::Declaration, Call.evaluate(nullptr));
  return true;
}

bool TokenInjectionParser::namesDecoratorMacro() {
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
  return P.Actions.TokenInjection().classifyMacroName(
             P.getCurScope(), Qual, const_cast<IdentifierInfo *>(NameII),
             NameLoc) == SemaTokenInjection::MacroNameKind::ExpressionMacro;
}

//===----------------------------------------------------------------------===//
// Receiver calls obj.name!(...)
//===----------------------------------------------------------------------===//
//
// The receiver is the tokens as written of the postfix-expression left of the
// '.' or '->', within the layer of its first token: the source, or the
// expansion that token comes from; a receiver that starts inside an
// expansion is the rest of that expansion and then the tokens after the
// call that produced it. The expansion replaces the whole postfix-expression
// (receiver included), which is then parsed again from its start.

void TokenInjectionParser::logInjectedTokens(ArrayRef<Token> Toks) {
  if (!LogInjected)
    return;
  unsigned Entry = InjectedLog.size();
  InjectedLog.emplace_back().Tokens.assign(Toks.begin(), Toks.end());
  // -fdump-lang-class-final: who made them and where, by the expansion the
  // newest relocated tokens are in (tokens re-injected from an earlier
  // expansion keep theirs).
  if (TokenInjectionDump *Dump =
          P.Actions.TokenInjection().getClassFinalDump()) {
    const SourceManager &SM = P.PP.getSourceManager();
    std::optional<SrcMgr::ExpansionInfo> Newest;
    FileID NewestFID;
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
        NewestFID = SM.getFileID(T.getLocation());
        NewestOffset = E.getOffset();
      }
    }
    if (Newest) {
      TokenInjectionDump::Origin O = Dump->originOf(
          Newest->getExpansionLocStart(), NewestFID,
          Newest->getKind() == SrcMgr::ExpansionKind::MacroCall);
      InjectedLog.back().DumpWho = O.Who;
      InjectedLog.back().DumpWhere = O.Where;
      InjectedLog.back().DumpKind = O.Kind;
      InjectedLog.back().DumpDecorator = O.Decorator;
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
    // The end of tokens parsed on their own (InjectedParseScope): the parse
    // stops at the end of their last token (the arguments of a typed macro
    // read for their types).
    if (!Inclusive && !Layer.empty() && Layer.back().getEndLoc() == Stop)
      return true;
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
  // '.' or '->', template_opt, a macro call name, or the name of a macro
  // declared without '!'.
  unsigned I = P.GetLookAheadToken(1).is(tok::kw_template) ? 2 : 1;
  bool Bang = macroCallName(P, I, /*Bracketless=*/true).has_value();
  if (!Bang) {
    const Token &Name = P.GetLookAheadToken(I);
    if (Name.isNot(tok::identifier) || Name.isExpandDisabled() ||
        !Name.getIdentifierInfo()->isTIPlainMacro())
      return false;
  }
  // The postfix-expression must have started where it is registered; a
  // suffix loop of something else (an Objective-C message, the recovery of
  // a constraint expression) does not splice.
  PostfixStartScope *Scope = InnermostPostfixStart;
  if (!Scope ||
      (LHS.isUsable() && !beginsAt(LHS.get()->getBeginLoc(), Scope->Start)))
    return false;
  if (!Bang)
    return splicePlainReceiverCall(LHS, *Scope, I);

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

static void plainCallAsBangCall(Preprocessor &PP, const Token &Name,
                                bool HasArgs, SmallVectorImpl<Token> &Out);

bool TokenInjectionParser::diagnoseTypeArgument(const Token &Name,
                                                unsigned NameIdx) {
  if (P.GetLookAheadToken(NameIdx + 1).isNot(tok::l_paren))
    return false;
  SourceLocation TypeLoc;
  {
    Parser::RevertingTentativeParsingAction Look(P);
    for (unsigned I = 0; I <= NameIdx; ++I)
      P.ConsumeAnyToken();
    P.ConsumeParen();
    while (P.Tok.isNot(tok::r_paren) && P.Tok.isNot(tok::eof)) {
      bool Ambiguous = false;
      if (P.isCXXTypeId(TentativeCXXTypeIdContext::InParens, Ambiguous)) {
        TypeLoc = P.Tok.getLocation();
        break;
      }
      if (!P.SkipUntil(tok::comma, tok::r_paren,
                       Parser::StopAtSemi | Parser::StopBeforeMatch))
        break;
      if (P.Tok.is(tok::comma))
        P.ConsumeToken();
    }
  }
  if (TypeLoc.isInvalid())
    return false;
  P.Diag(TypeLoc, diag::err_ti_plain_receiver_dependent_type)
      << Name.getIdentifierInfo();
  return true;
}

bool TokenInjectionParser::splicePlainReceiverCall(ExprResult &LHS,
                                                   PostfixStartScope &Scope,
                                                   unsigned NameIdx) {
  Token Name = P.GetLookAheadToken(NameIdx);
  if (!LHS.isUsable() || LHS.get()->containsErrors() ||
      !P.Actions.TokenInjection().hasPlainReceiverMacros(
          P.getCurScope(), Name.getIdentifierInfo(), Name.getLocation(),
          LHS.get()))
    return false;
  // A receiver whose type depends on a template parameter makes the call
  // wait for the instantiation (spec 3a.5): the member access is read, and
  // the macros are tried before it there (TemplateInstantiator), with the
  // arguments as expressions.
  if (LHS.get()->isTypeDependent()) {
    if (!diagnoseTypeArgument(Name, NameIdx))
      return false;
    // The call, reported: up to its ')'.
    for (unsigned I = 0; I <= NameIdx; ++I)
      P.ConsumeAnyToken();
    P.ConsumeParen();
    P.SkipUntil(tok::r_paren, Parser::StopAtSemi);
    LHS = ExprError();
    return true;
  }
  // The tokens as written: '.' or '->', 'template', the name, and the
  // bracketed group after it.
  SmallVector<Token, 16> Written;
  for (unsigned I = 0; I <= NameIdx; ++I) {
    Written.push_back(P.Tok);
    P.ConsumeAnyToken();
  }
  SmallVector<Token, 16> Group;
  SourceLocation End;
  bool Unterminated = false;
  bool HasArgs = parsePlainCallArguments(Group, End, Unterminated);
  if (Unterminated) {
    // Read again as written, not as a call.
    Written[NameIdx].setFlag(Token::DisableExpand);
    Written.append(Group.begin(), Group.end());
    enterTokensBeforeCurrent(Written);
    return false;
  }
  if (HasArgs)
    P.ConsumeAnyToken(); // ')'
  // Read as obj.name!(...), among the macros declared without '!'.
  SmallVector<Token, 16> Call(Written.begin(), Written.end());
  plainCallAsBangCall(P.PP, Name, HasArgs, Call);
  Call.erase(Call.begin() + NameIdx);
  Call.insert(Call.end(), Group.begin(), Group.end());
  enterTokensBeforeCurrent(Call);
  MacroCallParser Parser(*this);
  SemaTokenInjection::MacroExpansion Exp;
  if (!Parser.parseReceiverCall(Scope.Start, LHS, Exp, /*GivenReceiver=*/{},
                                /*OrMember=*/true)) {
    LHS = ExprError();
    return true;
  }
  if (Exp.NoneAccepted) {
    // No macro accepts them: the member access as written, the name not a
    // call again.
    P.ConsumeAnyToken();
    Written[NameIdx].setFlag(Token::DisableExpand);
    Written.append(Group.begin(), Group.end());
    enterTokensBeforeCurrent(Written);
    return false;
  }
  Parser.splice(Scope.Mark, MacroCallSite::CastExpression, Exp);
  Scope.Restarted = true;
  LHS = Scope.Restart();
  return true;
}

//===----------------------------------------------------------------------===//
// Operator macros
//===----------------------------------------------------------------------===//
//
// The selection is made on the parse of the operator
// expression and stands; receiver = the left or only operand as written,
// args = the right operand or what is between the brackets; the tokens of
// the expression are replaced by the expansion in parentheses (one operand),
// which is parsed from there as the replaced tokens would have
// been. Operators in the expansion select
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

FunctionDecl *TokenInjectionParser::selectOperatorMacro(
    const OperatorSite &Site, llvm::function_ref<ExprResult()> Build,
    ExprResult &Result) {
  if (Site.Selected)
    return Site.Selected;
  SemaTokenInjection::OperatorMacroScope Scope(P.Actions.TokenInjection(),
                                               Site.OpLoc);
  Result = Build();
  // Template code at an instantiation: the operands are known, so the
  // operator macro is selected now.
  if (!Scope.getSelected() && Result.isUsable() &&
      Result.get()->isTypeDependent() &&
      P.Actions.TokenInjection().isParsingTemplateCode())
    P.Actions.TokenInjection().selectKnownOperator(Result.get());
  return Scope.getSelected();
}

TokenInjectionParser::OperatorReplacement
TokenInjectionParser::operatorReplacement(const OperatorSite &Site) {
  // The replaced tokens start at Start; the closing bracket of a[...] and
  // a(...), and the '++' or '--' of a postfix operator, are the current
  // token, which is replaced too; otherwise the current token follows the
  // expression.
  OperatorReplacement R;
  R.ReceiverEnd = Site.OpLoc;
  if (Site.Form == OperatorForm::Binary) {
    R.Start = Site.LeftStart;
    if (R.Start)
      R.ReceiverBegin = R.Start->Loc;
    return R;
  }
  SourceLocation First =
      Site.Form == OperatorForm::Prefix ? Site.OpLoc : Site.OperandBegin;
  R.Scope = InnermostPostfixStart;
  if (R.Scope && beginsAt(First, R.Scope->Start))
    R.Start = OperandStart{R.Scope->Start, R.Scope->Mark};
  if (Site.Form == OperatorForm::Prefix) {
    R.ReceiverBegin = Site.OperandBegin;
    R.ReceiverEnd = P.Tok.getLocation();
  } else {
    // The operand starts where the postfix-expression does (a token of the
    // parse cache there stands for it).
    R.ReceiverBegin = R.Start ? R.Start->Loc : Site.OperandBegin;
    R.ReplacesCurrent = true;
  }
  return R;
}

SmallVector<Token, 32> TokenInjectionParser::operatorExpansion(
    const TokenSequence *Seq, const OperatorSite &Site,
    ArrayRef<Token> Receiver, ArrayRef<Token> Args, SourceRange Range,
    ParsedPieces &Pieces, SmallVectorImpl<ParsedRun> &Runs) {
  // The parse cache: the operands as parsed.
  noteParsedPiece(Pieces, Receiver, Site.ReceiverExpr);
  noteParsedPiece(Pieces, Args, Site.ArgsExpr);
  // The tokens stand for the operator expression as one operand, as if in
  // parentheses; the operators around it apply to the whole of it. The
  // parentheses are what an operator macro around the expression receives
  // with the tokens; the parser reads the tokens without them
  // (parseOperatorExpansion).
  auto Paren = [&](tok::TokenKind K) {
    Token T;
    T.startToken();
    T.setKind(K);
    P.PP.CreateString(tok::getPunctuatorSpelling(K), T);
    return T;
  };
  SmallVector<Token, 32> Expansion;
  Expansion.push_back(Paren(tok::l_paren));
  Expansion.append(Seq->tokens().begin(), Seq->tokens().end());
  Expansion.push_back(Paren(tok::r_paren));
  findParsedRuns(ArrayRef<Token>(Expansion).drop_front().drop_back(), 0, Pieces,
                 Runs);
  P.PP.relocateInjectedTokens(Expansion, Range,
                              SrcMgr::ExpansionKind::MacroCall);
  SmallVector<SourceLocation, 4> CopyLocs;
  separateCopies(Expansion, Range, {}, CopyLocs);
  return Expansion;
}

Token TokenInjectionParser::parsedOperatorExpansion(const FunctionDecl *Macro,
                                                    SourceLocation OpLoc,
                                                    ArrayRef<Token> Expansion,
                                                    ArrayRef<ParsedRun> Runs) {
  SourceLocation LParenLoc = Expansion.front().getLocation();
  SourceLocation RParenLoc = Expansion.back().getLocation();
  ExprResult E = parseOperatorExpansion(
      Macro, OpLoc, Expansion.drop_front().drop_back(), Runs);
  if (E.isUsable())
    E = P.Actions.ActOnParenExpr(LParenLoc, RParenLoc, E.get());
  Token Operand;
  Operand.startToken();
  Operand.setKind(E.isUsable() ? tok::annot_ti_parsed_operand
                               : tok::annot_primary_expr);
  Operand.setLocation(LParenLoc);
  Operand.setAnnotationEndLoc(RParenLoc);
  if (!E.isUsable()) {
    // An invalid expression, so that the error does not cascade.
    Parser::setExprAnnotation(Operand, ExprError());
    return Operand;
  }
  // The expression stands where it was parsed; a parse of the tokens at
  // another place (after backtracking into another kind of context) reads
  // them in their parentheses.
  auto *PO = new (P.Actions.Context) ParsedOperand;
  PO->Tokens = Expansion.copy(P.Actions.Context);
  PO->E = E.get();
  PO->Context = P.Actions.CurContext;
  PO->Unevaluated = P.Actions.isUnevaluatedContext();
  Operand.setAnnotationValue(PO);
  return Operand;
}

bool TokenInjectionParser::buildOperator(const OperatorSite &Site,
                                         llvm::function_ref<ExprResult()> Build,
                                         ExprResult &Result) {
  if (!ReceiverSitesActive ||
      (!Site.Selected && !P.Actions.TokenInjection().mayHaveOperatorMacros())) {
    Result = Build();
    return false;
  }
  FunctionDecl *Macro = selectOperatorMacro(Site, Build, Result);
  if (!Macro)
    return false;
  Result = ExprError();
  OperatorReplacement R = operatorReplacement(Site);
  SmallVector<Token, 16> Receiver, Args;
  bool HasArgs =
      Site.Form == OperatorForm::Bracket || Site.Form == OperatorForm::Binary;
  if (!R.Start ||
      !getReceiverTokens(R.ReceiverBegin, R.ReceiverEnd, Receiver) ||
      (HasArgs &&
       !getReceiverTokens(Site.ArgsBegin, P.Tok.getLocation(), Args))) {
    P.Diag(Site.OpLoc, diag::err_ti_macro_receiver_unavailable) << Macro;
    return false;
  }
  if (unsigned Max = P.getLangOpts().ExpansionDepth;
      Max && nestingDepth(Site.OpLoc) >= Max) {
    P.Diag(Site.OpLoc, diag::err_ti_expansion_depth) << Max;
    return false;
  }
  // The macro receives its operands with the calls in them replaced by
  // their expansions (the parse of the operands ran them).
  expandCallsIn(Receiver, Site.OpLoc);
  if (HasArgs)
    expandCallsIn(Args, Site.OpLoc);
  // The operator begins the range of the expansion, so that an operator in
  // it is one expansion deeper (expansionDepth).
  SourceLocation Last =
      R.ReplacesCurrent ? P.Tok.getLocation() : P.PrevTokLocation;
  const TokenSequence *Seq = P.Actions.TokenInjection().ActOnOperatorMacro(
      P.getCurScope(), Macro, Receiver, Args, Site.OpLoc,
      SourceRange(R.Start->Loc, Last));
  if (!Seq)
    return false;
  ParsedPieces Pieces;
  SmallVector<ParsedRun, 4> Runs;
  SmallVector<Token, 32> Expansion = operatorExpansion(
      Seq, Site, Receiver, Args, SourceRange(Site.OpLoc, Last), Pieces, Runs);
  // The tokens in their parentheses are what an operator around the
  // expression takes as its operand; the stream goes on after the last
  // replaced token.
  logInjectedTokens(Expansion);
  if (!InjectedLog.empty())
    InjectedLog.back().ReplacedEnd = Last;
  // The tokens are parsed on their own, as one expression, and one token
  // that stands for it replaces the operator expression. The current token
  // follows the expression: it stays after that token.
  SmallVector<Token, 2> Replacement;
  Replacement.push_back(
      parsedOperatorExpansion(Macro, Site.OpLoc, Expansion, Runs));
  if (!R.ReplacesCurrent)
    Replacement.push_back(P.Tok);
  spliceTokens(R.Start->Mark, Replacement);
  if (R.Scope) {
    R.Scope->Restarted = true;
    Result = R.Scope->Restart();
  } else {
    Result = P.ParseCastExpression(CastParseKind::AnyCastExpr);
  }
  return true;
}

//===----------------------------------------------------------------------===//
// The parse cache
//===----------------------------------------------------------------------===//

void TokenInjectionParser::noteParsedPiece(ParsedPieces &Pieces,
                                           ArrayRef<Token> Toks, Expr *E) {
  // One token is as cheap to parse again, and may be meant as a name. An
  // expression that cannot stand for its tokens elsewhere: an overload set,
  // a bound member function, a braced list, a pack expansion, an erroneous
  // expression. A dependent one is code of the template, which the
  // expansion of a call decided with the known arguments is; a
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

void TokenInjectionParser::separateCopies(MutableArrayRef<Token> Toks,
                                          SourceRange Site,
                                          ArrayRef<SourceLocation> Given,
                                          SmallVectorImpl<SourceLocation> &Made) {
  SourceManager &SM = P.PP.getSourceManager();
  llvm::SmallDenseSet<SourceLocation::UIntTy, 32> Seen;
  for (Token &T : Toks) {
    SourceLocation L = T.getLocation();
    // (An annotation stands for what it designates wherever it is.)
    if (L.isInvalid() || T.isAnnotation() || Seen.insert(L.getRawEncoding()).second)
      continue;
    SourceLocation New;
    if (Made.size() < Given.size()) {
      New = Given[Made.size()];
    } else if (L.isMacroID()) {
      // A token relocated to the site (relocateInjectedTokens()): a copy
      // there, spelled where the first is, introduced as the first is (a
      // bracket of a ^^{ } interpolated into itself is introduced at
      // each level).
      CharSourceRange Range = SM.getImmediateExpansionRange(L);
      New = P.PP.createInsertedExpansionLoc(
          SM.getImmediateSpellingLoc(L), Range.getBegin(), Range.getEnd(),
          T.getLength(), Range.isTokenRange(),
          SM.getSLocEntry(SM.getFileID(L)).getExpansion().getKind());
    } else {
      // A token written inside the site (an argument), which keeps its
      // location: the copy is expanded at the site.
      New = P.PP.createInsertedExpansionLoc(
          L, Site.getBegin(),
          Site.getEnd().isValid() ? Site.getEnd() : Site.getBegin(),
          T.getLength(), /*TokenRange=*/true, SrcMgr::ExpansionKind::Macro);
    }
    Made.push_back(New);
    T.setLocation(New);
  }
}

void TokenInjectionParser::findParsedRuns(ArrayRef<Token> Toks, unsigned From,
                                          const ParsedPieces &Pieces,
                                          SmallVectorImpl<ParsedRun> &Runs) {
  // Identity is by tokens, not by how the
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
  // template code parsed at an instantiation the expression is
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
  // are brackets too.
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
      // Also a call without a bracket (the '!' then ends it).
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
  // A statement macro has a receiver.
  if (!ReceiverSitesActive || !P.Actions.TokenInjection().mayHaveMacros(
                                  SemaTokenInjection::ReceiverMacros))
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
    // A receiver call at the start of what is not a declaration (also at
    // class scope).
    if (!findStatementCall(TIP, SC) || P.isDeclarationStatement())
      return false;
    break;
  case MacroCallSite::DeclSpecifier:
    // A type-specifier-seq starting with name.m!(...) or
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
// real calls depend on Site.
//===----------------------------------------------------------------------===//
// Macros declared without '!'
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
  // Deeper than -fexpansion-depth is an error.
  if (unsigned Max = P.getLangOpts().ExpansionDepth;
      Max && nestingDepth(Name.getLocation()) >= Max) {
    P.Diag(Name, diag::err_ti_expansion_depth) << Max;
    return false;
  }
  const TokenSequence *Seq = S.TokenInjection().expandPlainMacro(
      P.getCurScope(), Macro, Name.getLocation(), Args, Site, &Block);
  if (!Seq)
    return false;
  if (BlockOut)
    *BlockOut = Block;
  // What the implementation queued itself comes first.
  if (Block) {
    sema::EffectJournal &J = S.TokenInjection().getEffectJournal();
    unsigned Depth = nestingDepth(Name.getLocation()) + 1;
    for (const sema::PendingInjection &E : J.takePendingInjections(Block)) {
      SmallVector<Token, 32> Toks;
      if (beginInjection(E.Target, E.Seq, E.Site, Toks,
                         SrcMgr::ExpansionKind::Injection, Depth,
                         E.Call.getBegin()))
        Out.append(Toks.begin(), Toks.end());
    }
  }
  size_t Queued = Out.size();
  Out.append(Seq->tokens().begin(), Seq->tokens().end());
  P.PP.relocateInjectedTokens(MutableArrayRef<Token>(Out).drop_front(Queued),
                              Site, SrcMgr::ExpansionKind::MacroCall);
  PlainMacroNames Active =
      notePlainExpansion(Name.getIdentifierInfo(), Name.getLocation(),
                         ArrayRef<Token>(Out).drop_front(Queued));
  SmallVector<Token, 32> Prepared(Out.begin(), Out.end());
  prepareInjectedTokens(Prepared, /*Runs=*/{});
  Out.assign(Prepared.begin(), Prepared.end());
  disablePlainMacros(Out, Active);
  return true;
}

TokenInjectionParser::PlainMacroNames TokenInjectionParser::notePlainExpansion(
    const IdentifierInfo *Name, SourceLocation NameLoc, ArrayRef<Token> Own) {
  const SourceManager &SM = P.PP.getSourceManager();
  PlainMacroNames Active = {Name};
  for (SourceLocation L = NameLoc; L.isMacroID();
       L = SM.getImmediateMacroCallerLoc(L))
    if (auto It = PlainExpansions.find(SM.getFileID(L));
        It != PlainExpansions.end())
      Active.insert(It->second);
  for (const Token &T : Own)
    if (T.getLocation().isMacroID())
      PlainExpansions.try_emplace(SM.getFileID(T.getLocation()), Name);
  return Active;
}

void TokenInjectionParser::disablePlainMacros(MutableArrayRef<Token> Toks,
                                              const PlainMacroNames &Macros) {
  for (Token &T : Toks)
    if (T.is(tok::identifier) && Macros.count(T.getIdentifierInfo()))
      T.setFlag(Token::DisableExpand);
}

bool TokenInjectionParser::lexPlainMacroArguments(const Token &Name,
                                                  SmallVectorImpl<Token> &Args,
                                                  std::optional<Token> &After) {
  llvm::SaveAndRestore Collecting(CollectingPlainArgs, true);
  unsigned Depth = 0;
  do {
    Token T;
    P.PP.Lex(T);
    if (T.is(tok::eof)) {
      P.Diag(Name, diag::err_ti_macro_unterminated);
      After = T;
      return false;
    }
    Args.push_back(T);
    if (isOpenBracket(T))
      ++Depth;
    else if (isCloseBracket(T))
      --Depth;
  } while (Depth);
  return true;
}

/// Makes \p Toks the next tokens the preprocessor returns.
static void enterTokenStream(Preprocessor &PP, ArrayRef<Token> Toks) {
  if (Toks.empty())
    return;
  auto Buf = std::make_unique<Token[]>(Toks.size());
  llvm::copy(Toks, Buf.get());
  PP.EnterTokenStream(std::move(Buf), Toks.size(),
                      /*DisableMacroExpansion=*/true, /*IsReinject=*/true);
}

/// The tokens of \p Input after the \p Skip that queue_resume_at removed, up
/// to the end of a late-parsed member's tokens, without the end of the file
/// (which is lexed again).
static SmallVector<Token, 8>
unskippedInput(const TokenInjectionParser::InputSession &Input, unsigned Skip) {
  size_t RestEnd = Input.Tail ? *Input.Tail : Input.Read.size();
  SmallVector<Token, 8> Rest(Input.Read.begin() +
                                 std::min<size_t>(Skip, RestEnd),
                             Input.Read.begin() + RestEnd);
  if (!Rest.empty() && Rest.back().is(tok::eof))
    Rest.pop_back();
  return Rest;
}

static Token makeRewriteToken(Preprocessor &PP, tok::TokenKind K,
                              SourceLocation Loc);

/// The call without '!' of macros that choose among their declarations, at
/// \p Name, as the call with '!' that MacroCallParser reads (its arguments
/// at typed positions are analyzed where they are written): '!' after the
/// name and, unless \p HasArgs, an empty group at the name's own place,
/// which stands for none. Into \p Out.
static void plainCallAsBangCall(Preprocessor &PP, const Token &Name,
                                bool HasArgs, SmallVectorImpl<Token> &Out) {
  SourceLocation Loc = Name.getLocation();
  Out.push_back(Name);
  // A '!' follows it now.
  Out.back().clearFlag(Token::NoCallSuffix);
  Out.push_back(makeRewriteToken(PP, tok::exclaim, Loc));
  if (HasArgs)
    return;
  Out.push_back(makeRewriteToken(PP, tok::l_paren, Loc));
  Out.push_back(makeRewriteToken(PP, tok::r_paren, Loc));
}

bool TokenInjectionParser::expandPlainMacro(Token &Name, bool HasArgs) {
  if (CollectingPlainArgs)
    return false;
  CXXScopeSpec NoSS;
  bool Choose = false;
  FunctionDecl *Macro = P.Actions.TokenInjection().findPlainMacro(
      P.getCurScope(), NoSS, Name.getIdentifierInfo(), Name.getLocation(),
      &Choose);
  if (!Macro)
    return false;
  if (Choose) {
    SmallVector<Token, 4> Call;
    plainCallAsBangCall(P.PP, Name, HasArgs, Call);
    enterTokenStream(P.PP, Call);
    return true;
  }
  // The arguments: the bracketed group after the name, the brackets
  // included (preprocessor macros in it are replaced as it is read).
  SmallVector<Token, 16> Args;
  std::optional<Token> After;
  if (HasArgs)
    lexPlainMacroArguments(Name, Args, After);
  SourceLocation End =
      Args.empty() ? Name.getLocation() : Args.back().getLocation();
  SmallVector<Token, 32> Expansion;
  // The tokens after the call are read from the preprocessor into the
  // session and put back after the evaluation, but for those
  // queue_resume_at removes.
  beginInput(InputMode::Lexer, Name.getLocation());
  const ConstevalBlockDecl *Block = nullptr;
  if (!After)
    expandPlainCall(Macro, Name, Args, SourceRange(Name.getLocation(), End),
                    Expansion, &Block);
  auto [Skip, Input] = endInput(Block);
  enterTokenStream(P.PP, unskippedInput(Input, Skip));
  if (After)
    Expansion.push_back(*After);
  enterTokenStream(P.PP, Expansion);
  return true;
}

/// Whether the identifier at \p I of \p Toks, outside token sequence
/// literals, may be a use of a macro declared without '!': not after '.',
/// '->', '::' or '^^', not before '!', and not the name a macro declaration
/// declares, consteval X(parameters) = (Preprocessor::expandTIPlainMacro).
static bool mayUsePlainMacro(ArrayRef<Token> Toks, unsigned I) {
  const Token &T = Toks[I];
  if (T.isNot(tok::identifier) || T.isExpandDisabled() ||
      !T.getIdentifierInfo()->isTIPlainMacro())
    return false;
  if (I && Toks[I - 1].isOneOf(tok::period, tok::arrow, tok::coloncolon,
                               tok::caretcaret))
    return false;
  if (I + 1 < Toks.size() && Toks[I + 1].is(tok::exclaim))
    return false;
  if (!I || Toks[I - 1].isNot(tok::kw_consteval) || I + 1 == Toks.size() ||
      Toks[I + 1].isNot(tok::l_paren))
    return true;
  unsigned Depth = 0;
  for (unsigned J = I + 1; J != Toks.size(); ++J) {
    if (Toks[J].is(tok::l_paren))
      ++Depth;
    else if (Toks[J].is(tok::r_paren) && --Depth == 0)
      return !(J + 1 < Toks.size() && Toks[J + 1].is(tok::equal));
  }
  return true;
}

/// The index after the call of a macro declared without '!' whose name is at
/// \p I: after its bracketed group, if '(' follows; none if that group is
/// not closed.
static std::optional<unsigned> plainCallEnd(ArrayRef<Token> Toks, unsigned I) {
  unsigned E = I + 1;
  if (E == Toks.size() || Toks[E].isNot(tok::l_paren))
    return E;
  unsigned Depth = 0;
  for (; E < Toks.size(); ++E) {
    if (isOpenBracket(Toks[E]))
      ++Depth;
    else if (isCloseBracket(Toks[E]) && --Depth == 0)
      return E + 1;
  }
  return std::nullopt;
}

void TokenInjectionParser::expandPlainMacrosIn(SmallVectorImpl<Token> &Toks) {
  CXXScopeSpec NoSS;
  // The tokens of a literal among them are not looked up; the operand of an
  // interpolation that the literal fills in is code.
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
    bool Choose = false;
    FunctionDecl *Macro =
        !Literals.inLiteralTokens() && mayUsePlainMacro(Toks, I)
            ? P.Actions.TokenInjection().findPlainMacro(
                  P.getCurScope(), NoSS, T.getIdentifierInfo(), T.getLocation(),
                  &Choose)
            : nullptr;
    if (!Macro) {
      Note(T);
      ++I;
      continue;
    }
    Token Name = T;
    if (Choose) {
      SmallVector<Token, 4> Call;
      bool HasArgs = I + 1 < Toks.size() && Toks[I + 1].is(tok::l_paren);
      plainCallAsBangCall(P.PP, Name, HasArgs, Call);
      Toks.erase(Toks.begin() + I);
      Toks.insert(Toks.begin() + I, Call.begin(), Call.end());
      I += 2;
      continue;
    }
    std::optional<unsigned> E = plainCallEnd(Toks, I);
    if (!E) {
      P.Diag(Name, diag::err_ti_macro_unterminated);
      E = I + 1;
    }
    SmallVector<Token, 16> Args(Toks.begin() + I + 1, Toks.begin() + *E);
    SmallVector<Token, 32> Expansion;
    SourceRange Site(Name.getLocation(),
                     Args.empty() ? Name.getLocation()
                                  : Args.back().getLocation());
    expandPlainCall(Macro, Name, Args, Site, Expansion);
    Toks.erase(Toks.begin() + I, Toks.begin() + *E);
    Toks.insert(Toks.begin() + I, Expansion.begin(), Expansion.end());
    // The expansion is read again (expandPlainCall disabled the macros it
    // is an expansion of).
  }
}

//===----------------------------------------------------------------------===//
// The tokens after a block or a macro call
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

void TokenInjectionParser::beginInput(InputMode Mode, SourceLocation Call) {
  InputSession S;
  S.Id = NextInputSession++;
  S.Mode = Mode;
  S.Current = P.Tok.getLocation();
  S.InCopy = PackCopyTokens.contains(Call.isValid() ? Call : S.Current);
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
    // The end of a copy of a pack expansion's pattern, as a closing bracket.
    else if (S.InCopy && S.Depth == 0 &&
             !T.isOneOf(tok::l_paren, tok::l_square, tok::l_brace) &&
             PackCopyEnds.contains(T.getLocation()))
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

bool TokenInjectionParser::qualifiedPlainMacroAhead() {
  // [::] (identifier ::)* name, the qualifier possibly annotated already,
  // name naming macros declared without '!'.
  if (!P.Tok.isOneOf(tok::identifier, tok::coloncolon, tok::annot_cxxscope) ||
      !P.Actions.TokenInjection().mayHaveMacros(
          SemaTokenInjection::PlainMacros))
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
  return P.Tok.is(tok::annot_cxxscope) ||
         (!P.TryAnnotateCXXScopeToken() && P.Tok.is(tok::annot_cxxscope));
}

bool TokenInjectionParser::parsePlainCallArguments(SmallVectorImpl<Token> &Args,
                                                   SourceLocation &End,
                                                   bool &Unterminated) {
  if (P.Tok.isNot(tok::l_paren))
    return false;
  Token Open = P.Tok;
  SmallVector<Token, 16> Inner;
  parseMacroArguments(Inner, Unterminated);
  Args.push_back(Open);
  Args.append(Inner.begin(), Inner.end());
  if (Unterminated)
    return false;
  Args.push_back(P.Tok);
  End = P.Tok.getLocation();
  return true;
}

bool TokenInjectionParser::trySpliceReflectOperandCall() {
  if (P.getLangOpts().ProcMacro && qualifiedPlainMacroAhead())
    return false;
  return trySpliceMacroCall(MacroCallSite::DeclSpecifier);
}

bool TokenInjectionParser::splicePlainMacroCall(MacroCallSite Site) {
  if (!qualifiedPlainMacroAhead())
    return false;
  CXXScopeSpec SS;
  P.Actions.RestoreNestedNameSpecifierAnnotation(
      P.Tok.getAnnotationValue(), P.Tok.getAnnotationRange(), SS);
  Token Name = P.NextToken();
  if (Name.isNot(tok::identifier))
    return false;
  bool Choose = false;
  FunctionDecl *Macro = P.Actions.TokenInjection().findPlainMacro(
      P.getCurScope(), SS, Name.getIdentifierInfo(), Name.getLocation(),
      &Choose);
  if (!Macro)
    return false;
  if (Choose) {
    // Read as the qualified call with '!'.
    SmallVector<Token, 6> Call{P.Tok};
    P.ConsumeAnnotationToken();
    P.ConsumeToken();
    plainCallAsBangCall(P.PP, Name, P.Tok.is(tok::l_paren), Call);
    enterTokensBeforeCurrent(Call);
    return spliceRawMacroCall(Site);
  }
  Preprocessor::CurrentTokenMark Begin = P.PP.markCurrentToken(P.Tok);
  P.ConsumeAnnotationToken();
  SourceLocation End = P.ConsumeToken();
  SmallVector<Token, 16> Args;
  bool Unterminated = false;
  // Without a closed bracketed group, the current token follows the call.
  bool KeepCurrent = !parsePlainCallArguments(Args, End, Unterminated);
  SmallVector<Token, 32> Expansion;
  // The tokens after the call; what queue_resume_at removes is replaced
  // with the call.
  beginInput(KeepCurrent ? InputMode::AtCurrent : InputMode::AfterCurrent,
             Name.getLocation());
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

bool TokenInjectionParser::spliceKeywordMacroCall(MacroCallSite Site) {
  if (!P.Actions.TokenInjection().mayHaveMacros(
          SemaTokenInjection::KeywordMacros) ||
      P.Tok.isAnnotation())
    return false;
  const IdentifierInfo *II = P.Tok.getIdentifierInfo();
  if (!II || !II->isTIKeywordMacroName())
    return false;
  convertKeywordMacroName();
  return P.Tok.is(tok::identifier) && spliceMacroCall(Site);
}

void TokenInjectionParser::convertKeywordMacroName() {
  if (P.NextToken().is(tok::exclaim) &&
      P.GetLookAheadToken(2).isOneOf(tok::l_paren, tok::l_square,
                                     tok::l_brace))
    P.Tok.setKind(tok::identifier);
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
        P.Actions.TokenInjection().mayHaveMacros(
            SemaTokenInjection::ReceiverMacros) &&
        MacroCallParser::spliceLeadingReceiverCall(*this, Site))))
    return true;
  if (LangOpts.TokenSpliceStress)
    return spliceStressRun();
  return false;
}

bool TokenInjectionParser::spliceConstevalBlock(MacroCallSite Site) {
  SourceLocation Start = P.Tok.getLocation();
  Preprocessor::CurrentTokenMark Begin = P.PP.markCurrentToken(P.Tok);
  unsigned Max = P.getLangOpts().ExpansionDepth;
  if (Max && nestingDepth(Start) >= Max) {
    P.Diag(Start, diag::err_ti_expansion_depth) << Max;
    P.ConsumeParen();
    P.SkipUntil(tok::r_paren, Parser::StopAtSemi | Parser::StopBeforeMatch);
    if (P.Tok.is(tok::r_paren)) {
      SmallVector<Token, 1> Expansion;
      addErrorPlaceholder(Site, Start, Expansion);
      spliceTokens(Begin, Expansion);
    }
    return true;
  }
  // In a template the block runs when the parser reaches it, at
  // the definition, once; its tokens are ordinary template code and nothing
  // waits. (In template code that is read at an instantiation, a waiting
  // part after a macro call, the parser reaches it then.)
  SemaTokenInjection::DefinitionBlockScope AtDefinition(
      P.Actions.TokenInjection(),
      (P.TemplateParameterDepth > 0 ||
       P.Actions.CurContext->isDependentContext()) &&
          !P.Actions.TokenInjection().isParsingTemplateCode());
  SourceLocation OuterParenBlock =
      std::exchange(ParenBlockLoc, P.NextToken().getLocation());
  P.ConsumeParen();
  SourceLocation DeclEnd;
  InParenBlock = true;
  ParenBlockTokens.clear();
  unsigned Errors = P.PP.getDiagnostics().getNumErrors();
  P.ParseConstevalBlockDeclaration(DeclEnd);
  ParenBlockLoc = OuterParenBlock;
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
  // A block with an error that queued nothing: as for too deep a nesting.
  if (Expansion.empty() && P.PP.getDiagnostics().getNumErrors() != Errors)
    addErrorPlaceholder(Site, Start, Expansion);
  // The construct, brackets included, is replaced by what the block queued;
  // reading goes on from the first of these tokens.
  spliceTokens(Begin, Expansion);
  return true;
}

void TokenInjectionParser::addErrorPlaceholder(MacroCallSite Site,
                                               SourceLocation Start,
                                               SmallVectorImpl<Token> &Toks) {
  // An invalid expression stands for the construct, so that nothing more is
  // reported about it.
  if (Site == MacroCallSite::Declaration ||
      Site == MacroCallSite::MemberDeclaration ||
      Site == MacroCallSite::Enumerator)
    return;
  Token Placeholder;
  Placeholder.startToken();
  Placeholder.setKind(tok::annot_primary_expr);
  Placeholder.setLocation(Start);
  Placeholder.setAnnotationEndLoc(P.Tok.getLocation());
  Parser::setExprAnnotation(Placeholder, ExprError());
  Toks.push_back(Placeholder);
}

//===----------------------------------------------------------------------===//
// Expression macros
//===----------------------------------------------------------------------===//

/// The number of tokens of the operator-function-id after 'operator' that
/// starts at the \p I-th token: one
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

/// Reads a macro declaration ahead of the current token, by index from it,
/// and rewrites it (rewriteMacroDeclaration):
///   friend_opt consteval name ! ( params ) = impl ;
///   friend_opt consteval operator-function-id ( params ) = impl ;
///   friend_opt consteval name ( ... ) = impl ;
/// A deleted declaration has 'delete' for impl.
struct TokenInjectionParser::MacroDeclarationRewriter {
  MacroDeclarationRewriter(TokenInjectionParser &TIP, Parser &P,
                           Parser::DeclSpecContext DSC)
      : TIP(TIP), P(P), DSC(DSC) {}

  TokenInjectionParser &TIP;
  Parser &P;
  Parser::DeclSpecContext DSC;

  bool WroteFriend = false;
  /// The index of 'consteval'.
  unsigned ConstevalIdx = 0;
  /// The name: an identifier, a keyword or 'operator' and what follows it,
  /// with the template arguments of an explicit specialization.
  unsigned NameIdx = 0, NameLen = 0;
  Token NameTok;
  bool IsOperator = false;
  /// Declared without '!' (an identifier followed by '(').
  bool NoBang = false;
  /// A keyword other than those that may name a macro.
  bool BadKeywordName = false;
  /// The parameter list's brackets.
  unsigned OpenIdx = 0, CloseIdx = 0;
  /// The token after the parameters.
  Token After;
  bool HasEq = false;
  /// '= delete': the declaration has no implementation.
  bool Deleted = false;
  /// The name as diagnostics show it, quoted.
  std::string Display;
  /// The last token replaced, the end of the implementation, and whether a
  /// ';' must be supplied (none follows the replaced tokens).
  unsigned Last = 0, ImplEnd = 0;
  bool AddSemi = false;
  bool Erroneous = false;
  /// A receiver parameter 'this', and one of a position with a written type
  /// that takes any receiver.
  bool Receiver = false, AnyReceiver = false;

  const Token &peek(unsigned I) const { return peekToken(P, I); }

  /// Rewrites the declaration if one is ahead; else nothing is consumed.
  void run(DeclSpec &DS) {
    if (!readName() || !readParameters())
      return;
    Display = displayName();
    readEnd();
    checkForm();
    Preprocessor::CurrentTokenMark Begin = P.PP.markCurrentToken(P.Tok);
    SmallVector<Token, 32> Written = takeTokens();
    TIP.spliceTokens(Begin, rewritten(Written));
    Expr *Impl =
        HasEq && !Erroneous && !Deleted ? parseImplementation() : nullptr;
    // A macro without '!' with a 'this' parameter has the receiver form
    // under its own name (isPlainMacro).
    unsigned Form = IsOperator ? TIMacroAttr::OperatorForm
                    : Receiver ? TIMacroAttr::ReceiverForm
                    : NoBang   ? TIMacroAttr::NoBangForm
                               : TIMacroAttr::PlainForm;
    DS.setTIMacro(Form, Impl, AnyReceiver);
  }

  /// The index after the template arguments of name<args>!, which start at
  /// \p I: the index of the '!'; none if they do not end there.
  std::optional<unsigned> afterTemplateArgs(unsigned I) const {
    int Angles = 0;
    unsigned Depth = 0;
    for (;; ++I) {
      const Token &T = peek(I);
      if (T.isOneOf(tok::eof, tok::semi))
        return std::nullopt;
      if (isOpenBracket(T))
        ++Depth;
      else if (isCloseBracket(T) && Depth-- == 0)
        return std::nullopt;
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
      return std::nullopt;
    return I + 1;
  }

  /// friend_opt consteval, then name ! or an operator-function-id or a name
  /// without '!', then '('.
  bool readName() {
    WroteFriend = P.Tok.is(tok::kw_friend);
    ConstevalIdx = WroteFriend ? 1 : 0;
    if (peek(ConstevalIdx).isNot(tok::kw_consteval))
      return false;
    NameIdx = ConstevalIdx + 1;
    NameTok = peek(NameIdx);
    unsigned BangIdx = NameIdx + 1;
    if (NameTok.is(tok::identifier) && peek(BangIdx).is(tok::less)) {
      std::optional<unsigned> Bang = afterTemplateArgs(BangIdx);
      if (!Bang)
        return false;
      BangIdx = *Bang;
    }
    // A keyword names a macro when 'kw ! (' never begins standard code;
    // another keyword is an error.
    const IdentifierInfo *NameII =
        NameTok.isAnnotation() ? nullptr : NameTok.getIdentifierInfo();
    bool KeywordName =
        NameTok.isNot(tok::identifier) && NameTok.isNot(tok::kw_operator) &&
        NameII && BangIdx == NameIdx + 1 && peek(BangIdx).is(tok::exclaim) &&
        peek(BangIdx + 1).is(tok::l_paren);
    BadKeywordName = KeywordName && !NameII->isTIKeywordMacroName();
    if ((NameTok.is(tok::identifier) || KeywordName) &&
        peek(BangIdx).is(tok::exclaim)) {
      NameLen = BangIdx - NameIdx;
    } else if (NameTok.is(tok::kw_operator)) {
      unsigned L = operatorIdLength(P, NameIdx + 1);
      if (!L)
        return false;
      NameLen = 1 + L;
      IsOperator = true;
    } else if (NameTok.is(tok::identifier) &&
               peek(NameIdx + 1).is(tok::l_paren)) {
      // consteval name(...) = impl;
      NameLen = 1;
      NoBang = true;
    } else {
      return false;
    }
    OpenIdx = NameIdx + NameLen + (IsOperator || NoBang ? 0 : 1);
    return peek(OpenIdx).is(tok::l_paren);
  }

  /// Whether the name, written without '!', is that of the class whose
  /// members are being declared: 'name ( params ) = delete' declares a
  /// constructor there.
  bool namesConstructor() const {
    return DSC == Parser::DeclSpecContext::DSC_class &&
           P.Actions.isCurrentClassName(*NameTok.getIdentifierInfo(),
                                        P.getCurScope());
  }

  /// The parameter list, by brackets, and whether '= impl' follows. An
  /// operator-function-id declaration without '= x' (or with '= default')
  /// is an ordinary declaration; without '!', only 'name ( params ) = impl'
  /// is a macro (a constructor '= default', '= delete' is not).
  bool readParameters() {
    unsigned Depth = 0;
    for (CloseIdx = OpenIdx;; ++CloseIdx) {
      const Token &T = peek(CloseIdx);
      if (T.is(tok::eof))
        return false;
      if (isOpenBracket(T))
        ++Depth;
      else if (isCloseBracket(T) && --Depth == 0)
        break;
    }
    After = peek(CloseIdx + 1);
    HasEq = After.is(tok::equal);
    const Token &AfterEq = peek(CloseIdx + 2);
    if (IsOperator && (!HasEq || AfterEq.isOneOf(tok::kw_default, tok::semi)))
      return false;
    if (NoBang &&
        (!HasEq ||
         AfterEq.isOneOf(tok::kw_default, tok::semi, tok::numeric_constant) ||
         (AfterEq.is(tok::kw_delete) && namesConstructor())))
      return false;
    return true;
  }

  std::string displayName() const {
    std::string Display = "'";
    for (unsigned J = NameIdx; J != NameIdx + NameLen; ++J) {
      const Token &T = peek(J);
      if (J != NameIdx && T.is(tok::identifier))
        Display += ' ';
      const char *Punct = tok::getPunctuatorSpelling(T.getKind());
      Display += Punct ? std::string(Punct) : P.PP.getSpelling(T);
      if (J == NameIdx && IsOperator && peek(J + 1).is(tok::kw_co_await))
        Display += ' ';
    }
    return Display + "'";
  }

  /// The index of the ';' or closing bracket that ends the declaration's
  /// tokens from \p I, at their own level (or of the eof).
  unsigned declarationEnd(unsigned I) const {
    unsigned Depth = 0;
    for (;; ++I) {
      const Token &T = peek(I);
      if (T.is(tok::eof) ||
          (Depth == 0 && T.isOneOf(tok::semi, tok::r_brace, tok::r_paren,
                                   tok::r_square)))
        return I;
      if (isOpenBracket(T))
        ++Depth;
      else if (isCloseBracket(T))
        --Depth;
    }
  }

  /// The index of the '}' that closes the '{' at \p I (or of the eof).
  unsigned braceGroupEnd(unsigned I) const {
    unsigned Depth = 0;
    for (;; ++I) {
      const Token &T = peek(I);
      if (T.is(tok::eof))
        return I;
      if (T.is(tok::l_brace))
        ++Depth;
      else if (T.is(tok::r_brace) && --Depth == 0)
        return I;
    }
  }

  /// Where the declaration ends: after '= impl', or, without one (an error),
  /// after a body or the rest of the declaration (a cv-qualifier before
  /// '= impl', say: one error).
  void readEnd() {
    if (HasEq) {
      ImplEnd = declarationEnd(CloseIdx + 2);
      Last = ImplEnd - 1;
      AddSemi = peek(ImplEnd).isNot(tok::semi);
      Deleted =
          ImplEnd == CloseIdx + 3 && peek(CloseIdx + 2).is(tok::kw_delete);
      if (ImplEnd == CloseIdx + 2) {
        P.Diag(peek(ImplEnd), diag::err_ti_macro_decl_empty_impl)
            << IsOperator << Display;
        Erroneous = true;
      }
      return;
    }
    P.Diag(After, diag::err_ti_macro_decl_expected_impl) << IsOperator
                                                          << Display;
    Erroneous = true;
    Last = CloseIdx;
    if (After.is(tok::l_brace))
      Last = braceGroupEnd(CloseIdx + 1);
    else if (After.isNot(tok::semi))
      Last = declarationEnd(CloseIdx + 1) - 1;
    AddSemi = peek(Last + 1).isNot(tok::semi);
  }

  /// A macro without '!' takes the parameters of 3.4 (with
  /// -fexperimental-macro-support: '(...)' only); a keyword name must be one
  /// that may name a macro.
  void checkForm() {
    if (NoBang && P.getLangOpts().ExperimentalMacroSupport &&
        !(CloseIdx == OpenIdx + 2 && peek(OpenIdx + 1).is(tok::ellipsis))) {
      P.Diag(peek(OpenIdx), diag::err_ti_plain_macro_params);
      Erroneous = true;
    }
    if (BadKeywordName) {
      StringRef Name = NameTok.getIdentifierInfo()->getName();
      P.Diag(NameTok, diag::err_ti_macro_keyword_name) << Name;
      P.Diag(NameTok, diag::note_ti_macro_keyword_name) << Name;
      Erroneous = true;
    }
  }

  /// Consumes the tokens to the last one replaced, and returns them.
  SmallVector<Token, 32> takeTokens() {
    SmallVector<Token, 32> Written;
    for (unsigned J = 0;; ++J) {
      Written.push_back(P.Tok);
      if (J == Last)
        return Written;
      P.ConsumeAnyToken();
    }
  }

  Token makeToken(tok::TokenKind K, SourceLocation Loc) const {
    return makeRewriteToken(P.PP, K, Loc);
  }

  /// The rewrite of \p Written: 'impl ;' (the ';' marked by the location of
  /// '='), then the declaration 'static_opt consteval decltype(auto) NAME (
  /// params ) ;'. The implementation is a name, resolved as one
  /// (SemaTokenInjection::ActOnMacroDeclaration). A deleted declaration is
  /// that of a deleted function: no 'impl ;', and '= delete' after the
  /// parameters.
  SmallVector<Token, 32> rewritten(ArrayRef<Token> Written) {
    SmallVector<Token, 32> Rewrite;
    if (HasEq && !Erroneous && !Deleted) {
      Rewrite.append(Written.begin() + CloseIdx + 2, Written.begin() + ImplEnd);
      Rewrite.push_back(makeToken(tok::semi, After.getLocation()));
    }
    // At class scope a macro is a member, named through the class, unless it
    // is declared a friend. An operator macro follows the rules of operator
    // overloading: at class scope it is an ordinary member operator.
    if (DSC == Parser::DeclSpecContext::DSC_class && !WroteFriend &&
        !IsOperator)
      Rewrite.push_back(
          makeToken(tok::kw_static, Written[ConstevalIdx].getLocation()));
    Rewrite.append(Written.begin(), Written.begin() + NameIdx);
    SourceLocation NameLoc = Written[NameIdx].getLocation();
    for (tok::TokenKind K :
         {tok::kw_decltype, tok::l_paren, tok::kw_auto, tok::r_paren})
      Rewrite.push_back(makeToken(K, NameLoc));
    appendName(Rewrite, Written);
    appendParameters(Rewrite, Written);
    if (Deleted && !Erroneous)
      Rewrite.append(Written.begin() + CloseIdx + 1, Written.begin() + ImplEnd);
    if (AddSemi)
      Rewrite.push_back(makeToken(tok::semi, Written[Last].getEndLoc()));
    return Rewrite;
  }

  void appendName(SmallVectorImpl<Token> &Rewrite, ArrayRef<Token> Written) {
    ArrayRef<Token> Name = Written.slice(NameIdx, NameLen);
    if (IsOperator || NoBang) {
      // A macro without '!' is declared with its name, which is not a use of
      // a visible macro of the name when it is read again.
      Rewrite.append(Name.begin(), Name.end());
      if (NoBang)
        Rewrite.back().setFlag(Token::DisableExpand);
      return;
    }
    // The name is the identifier "name!", followed by the template
    // arguments of an explicit specialization.
    Token Id = Name.front();
    Id.setKind(tok::identifier); // also a keyword name
    Id.setIdentifierInfo(P.Actions.TokenInjection().getMacroIdentifier(
        Name.front().getIdentifierInfo()));
    Rewrite.push_back(Id);
    Rewrite.append(Name.begin() + 1, Name.end());
  }

  /// The parameters, without a 'this' before the first one; a member
  /// operator macro keeps it (an explicit object parameter). A receiver
  /// 'this ...' accepts any receiver, as plain tokens, and does not rank it:
  /// followed by '...' only (or by nothing), the receiver and the arguments
  /// meet the parameter list '(...)'; followed by a position with a written
  /// type, the receiver is a parameter 'auto &&' that selectMacro leaves out
  /// of the ranking (AnyReceiver).
  void appendParameters(SmallVectorImpl<Token> &Rewrite,
                        ArrayRef<Token> Written) {
    unsigned FirstParam = OpenIdx + 1;
    bool MemberOperator =
        IsOperator && DSC == Parser::DeclSpecContext::DSC_class && !WroteFriend;
    bool HasThis = Written[FirstParam].is(tok::kw_this);
    Receiver = !IsOperator && HasThis;
    unsigned Skip = HasThis && !MemberOperator ? 1 : 0;
    if (Receiver && FirstParam + 2 < CloseIdx &&
        Written[FirstParam + 1].is(tok::ellipsis) &&
        Written[FirstParam + 2].is(tok::comma)) {
      Skip = 3;
      AnyReceiver = !(Written[FirstParam + 3].is(tok::ellipsis) &&
                      FirstParam + 4 == CloseIdx);
    }
    Rewrite.push_back(Written[OpenIdx]);
    if (AnyReceiver)
      for (tok::TokenKind K : {tok::kw_auto, tok::ampamp, tok::comma})
        Rewrite.push_back(makeToken(K, Written[FirstParam].getLocation()));
    Rewrite.append(Written.begin() + FirstParam + Skip,
                   Written.begin() + CloseIdx + 1);
  }

  /// Parses 'impl ;' of the rewrite: the implementation, which is named, not
  /// called here (a consteval function named outside an immediate
  /// invocation is no escaping reference). Null if it is erroneous.
  Expr *parseImplementation() {
    SourceLocation EqLoc = After.getLocation();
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
    auto AtEnd = [&] {
      return P.Tok.is(tok::semi) && P.Tok.getLocation() == EqLoc;
    };
    if (!AtEnd()) {
      if (E.isUsable())
        P.Diag(P.Tok, diag::err_ti_macro_decl_after_impl) << IsOperator
                                                           << Display;
      E = ExprError();
      while (!AtEnd() && P.Tok.isNot(tok::eof))
        P.ConsumeAnyToken();
    }
    if (P.Tok.is(tok::semi))
      P.ConsumeToken();
    return E.isUsable() ? E.get() : nullptr;
  }
};

void TokenInjectionParser::rewriteMacroDeclaration(
    DeclSpec &DS, Parser::DeclSpecContext DSC) {
  using Ctx = Parser::DeclSpecContext;
  if (DSC != Ctx::DSC_normal && DSC != Ctx::DSC_class &&
      DSC != Ctx::DSC_top_level)
    return;
  MacroDeclarationRewriter(*this, P, DSC).run(DS);
}

/// Whether \p D, or a member of the class \p D, at any depth, has decorators
/// that run on each specialization.
static bool decoratedPerSpecialization(const Decl *D) {
  if (const auto *A = D->getAttr<TIDecoratorsAttr>(); A && A->getPerSpecialization())
    return true;
  const auto *RD = dyn_cast<CXXRecordDecl>(D);
  return RD && RD->isThisDeclarationADefinition() &&
         llvm::any_of(RD->decls(), decoratedPerSpecialization);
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
  // A decorated declaration of a templated function: its
  // decorators run on each specialization, where it is instantiated, with
  // the names visible before it. A local class runs them at its own
  // instantiation, in that place too (define_outside into the block).
  if (P.Actions.CurContext->isDependentContext() && Begin.isValid()) {
    for (unsigned I = First, N = Stmts.size(); I != N; ++I) {
      auto *DS = dyn_cast<DeclStmt>(Stmts[I]);
      if (!DS || llvm::none_of(DS->decls(), decoratedPerSpecialization))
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
}
