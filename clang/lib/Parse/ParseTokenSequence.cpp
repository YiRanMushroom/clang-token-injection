//===--- ParseTokenSequence.cpp - Token sequence literals -----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The parser of token sequence literals ^^{ ... } (clang/docs/TokenInjection.rst,
// P3294R2 4, P4380R1 2 and 4.2). The tokens between the braces are kept as
// the preprocessor delivers them, never parsed; braces must balance and the
// first unmatched '}' ends the literal. Interpolations are parsed where the
// literal is written and become one slot token each:
//
//   \(e)  ${e}  $name    the value of e (__interp)
//   \(p...)              the elements of a pack, separated by commas
//   \(p...; sep)         ... separated by sep
//   \tokens(e)           a token sequence (P3294R2 spelling)
//   \id(args)            the identifier std::meta::id(args)
//   \$name               the identifier '$name' (not an interpolation)
//
// A literal written inside the literal is copied as tokens with its
// interpolators: an interpolator belongs to the innermost literal around it.
// After the backslash, each '^' (and each '^^', one token, twice) moves it one
// literal outward, so \^(e) inside a nested literal belongs to this one.
// $name and ${e} always belong to the innermost literal.
//
// The brace balancing and the scanning of '$' forms are adapted from
// brevzin/llvm-project, branch compiler-explorer/barry, commit 954c3daea842,
// clang/lib/Parse/ParseReflect.cpp:30-330 (there, a backslash per level and
// annotation tokens instead of slots; the lowering is ours,
// SemaTokenSequence.cpp).
//
//===----------------------------------------------------------------------===//

#include "clang/AST/StmtTokenInjection.h"
#include "clang/AST/TokenSequenceLexing.h"
#include "clang/Basic/CharInfo.h"
#include "clang/Basic/DiagnosticParse.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Parse/RAIIObjectsForParser.h"
#include "clang/Parse/TokenInjectionParser.h"
#include "clang/Sema/SemaTokenInjection.h"
#include "llvm/ADT/ScopeExit.h"
#include "llvm/Support/SaveAndRestore.h"

using namespace clang;

using InterpolationKind = SemaTokenInjection::InterpolationKind;

class TokenInjectionParser::LiteralParser {
public:
  explicit LiteralParser(Parser &P) : P(P), Actions(P.Actions) {}

  ExprResult parse(SourceLocation OpLoc);

private:
  /// The interpolator forms after a backslash (and its carets).
  enum class Form { None, Paren, Tokens, Id, Dollar };

  bool isSingleChar(const Token &T, char C) const {
    return T.is(tok::unknown) && T.getLength() == 1 &&
           T.getLocation().isValid() &&
           *P.PP.getSourceManager().getCharacterData(T.getLocation()) == C;
  }
  /// '$name', '$' or '$a$b' as an identifier (dollars in identifiers), or a
  /// lone '$' token (without them).
  bool isDollarStart(const Token &T) const {
    if (T.is(tok::identifier))
      return T.getIdentifierInfo()->getName().starts_with("$");
    return isSingleChar(T, '$');
  }

  /// Consumes the current token without the parser's delimiter counting:
  /// the tokens of a literal need not balance.
  void consumeRaw() {
    P.PrevTokLocation = P.Tok.getLocation();
    P.PP.Lex(P.Tok);
  }
  void pushRaw() {
    // A token of the parse cache: the tokens it stands for (GCC).
    if (P.Tok.is(tok::annot_ti_parsed_operand)) {
      ArrayRef<Token> PT = getParsedOperandTokens(P.Tok);
      Toks.append(PT.begin(), PT.end());
    } else {
      Toks.push_back(P.Tok);
    }
    consumeRaw();
  }

  void addSlot(SourceLocation Loc, bool LeadingSpace, ExprResult Piece);
  void handleBackslash(unsigned Depth);
  void handleDollar();
  ExprResult parseParenOperand(SourceLocation Loc);
  /// 'e', 'p...' or 'p...; sep', then \p Close.
  ExprResult parseValueOperand(SourceLocation Loc, tok::TokenKind Close);
  ExprResult parseTokensOperand(SourceLocation Loc);
  ExprResult parseIdOperand(SourceLocation Loc);
  /// Skips to the closing \p Close of an operand after an error.
  ExprResult skipOperand(tok::TokenKind Close);

  ExprResult build(InterpolationKind K, SourceLocation Loc, MultiExprArg Args) {
    // An interpolator of no enclosing literal: its operand is parsed for its
    // own errors, but nothing is built from it.
    if (OperandOnly)
      return ExprError();
    return Actions.TokenInjection().BuildTokenInterpolation(K, Loc, Args);
  }
  ExprResult build(InterpolationKind K, SourceLocation Loc, Expr *E) {
    return build(K, Loc, MultiExprArg(&E, 1));
  }

  Parser &P;
  Sema &Actions;
  SmallVector<Token, 32> Toks;
  SmallVector<Expr *, 4> Pieces;
  bool Invalid = false;
  /// Parsing the operand of an interpolator whose level is wrong.
  bool OperandOnly = false;
};

void TokenInjectionParser::LiteralParser::addSlot(SourceLocation Loc,
                                                  bool LeadingSpace,
                                                  ExprResult Piece) {
  if (Piece.isInvalid() || !Piece.get()) {
    Invalid = true;
    return;
  }
  Token Slot = CXXTokenSequenceExpr::makeInterpolationSlot(Loc);
  Slot.setFlagValue(Token::LeadingSpace, LeadingSpace);
  Toks.push_back(Slot);
  Pieces.push_back(Piece.get());
}

ExprResult TokenInjectionParser::LiteralParser::skipOperand(
    tok::TokenKind Close) {
  P.SkipUntil(Close, Parser::StopBeforeMatch);
  if (P.Tok.is(Close))
    P.ConsumeAnyToken();
  return ExprError();
}

ExprResult
TokenInjectionParser::LiteralParser::parseParenOperand(SourceLocation Loc) {
  P.ConsumeParen();
  return parseValueOperand(Loc, tok::r_paren);
}

ExprResult
TokenInjectionParser::LiteralParser::parseValueOperand(SourceLocation Loc,
                                                       tok::TokenKind Close) {
  ExprResult E = P.ParseExpression();
  if (E.isInvalid())
    return skipOperand(Close);
  SourceLocation EllipsisLoc;
  if (P.Tok.is(tok::ellipsis)) {
    EllipsisLoc = P.ConsumeToken();
    E = Actions.ActOnPackExpansion(E.get(), EllipsisLoc);
    if (E.isInvalid())
      return skipOperand(Close);
  }
  Expr *Sep = nullptr;
  if (P.Tok.is(tok::semi)) {
    SourceLocation SemiLoc = P.ConsumeToken();
    if (EllipsisLoc.isInvalid()) {
      P.Diag(SemiLoc, diag::err_ti_interp_separator_without_pack);
      return skipOperand(Close);
    }
    ExprResult S = P.ParseAssignmentExpression();
    if (S.isInvalid())
      return skipOperand(Close);
    if (P.Tok.is(tok::semi)) {
      P.Diag(P.Tok, diag::err_ti_interp_extra_separator);
      return skipOperand(Close);
    }
    Sep = S.get();
  }
  if (P.ExpectAndConsume(Close))
    return skipOperand(Close);
  if (Sep) {
    Expr *Args[] = {Sep, E.get()};
    return build(InterpolationKind::List, Loc, Args);
  }
  return build(EllipsisLoc.isValid() ? InterpolationKind::Comma
                                     : InterpolationKind::Value,
               Loc, E.get());
}

ExprResult
TokenInjectionParser::LiteralParser::parseTokensOperand(SourceLocation Loc) {
  P.ConsumeParen();
  // Exactly one token sequence: '\tokens(a, b)' is an error.
  ExprResult E = P.ParseAssignmentExpression();
  if (E.isInvalid() || P.ExpectAndConsume(tok::r_paren))
    return skipOperand(tok::r_paren);
  return build(InterpolationKind::Tokens, Loc, E.get());
}

ExprResult
TokenInjectionParser::LiteralParser::parseIdOperand(SourceLocation Loc) {
  P.ConsumeParen();
  if (P.Tok.is(tok::r_paren)) {
    P.Diag(Loc, diag::err_ti_interp_id_args);
    P.ConsumeParen();
    return ExprError();
  }
  SmallVector<Expr *, 4> Args;
  if (P.ParseExpressionList(Args) || P.ExpectAndConsume(tok::r_paren))
    return skipOperand(tok::r_paren);
  return build(InterpolationKind::Id, Loc, Args);
}

void TokenInjectionParser::LiteralParser::handleBackslash(unsigned Depth) {
  Token Backslash = P.Tok;
  // The carets after the backslash: the level.
  unsigned N = 1, Level = 0;
  for (;; ++N) {
    Token T = P.GetLookAheadToken(N);
    if (T.is(tok::caret))
      Level += 1;
    else if (T.is(tok::caretcaret))
      Level += 2;
    else
      break;
  }
  Token Next = P.GetLookAheadToken(N);
  Form F = Form::None;
  if (Next.is(tok::l_paren)) {
    F = Form::Paren;
  } else if (Next.is(tok::identifier) &&
             P.GetLookAheadToken(N + 1).is(tok::l_paren)) {
    if (Next.getIdentifierInfo()->isStr("tokens"))
      F = Form::Tokens;
    else if (Next.getIdentifierInfo()->isStr("id"))
      F = Form::Id;
  } else if (Level == 0 && N == 1 && isDollarStart(Next)) {
    F = Form::Dollar;
  }

  // Not an interpolator. Inside a nested literal, the literal it belongs to
  // diagnoses it when it is parsed.
  if (F == Form::None) {
    if (Depth == 0) {
      P.Diag(Backslash, diag::err_ti_bad_interpolator);
      Invalid = true;
      consumeRaw();
    } else {
      pushRaw();
    }
    return;
  }
  // \$name: the identifier as written.
  if (F == Form::Dollar) {
    if (Depth == 0)
      consumeRaw();
    else
      pushRaw();
    pushRaw();
    return;
  }
  // An interpolator of a nested literal: copied as tokens.
  if (Level < Depth) {
    pushRaw();
    return;
  }
  if (Level > Depth) {
    P.Diag(Backslash, diag::err_ti_interp_level) << Level << Depth;
    P.Diag(Backslash, diag::note_ti_interp_level);
    Invalid = true;
    // The operand is parsed, to recover, and not interpolated.
  }

  SourceLocation Loc = Backslash.getLocation();
  bool LeadingSpace = Backslash.hasLeadingSpace();
  for (unsigned I = 0; I != N; ++I)
    consumeRaw(); // the backslash and the carets
  if (F != Form::Paren)
    consumeRaw(); // 'tokens' or 'id'
  unsigned Errors = P.Diags.getNumErrors();
  llvm::SaveAndRestore OnlyParse(OperandOnly, Level > Depth);
  ExprResult Piece = F == Form::Paren    ? parseParenOperand(Loc)
                     : F == Form::Tokens ? parseTokensOperand(Loc)
                                         : parseIdOperand(Loc);
  if (Level != 0 && P.Diags.getNumErrors() != Errors)
    P.Diag(Loc, diag::note_ti_interp_level_lookup);
  addSlot(Loc, LeadingSpace, Piece);
}

void TokenInjectionParser::LiteralParser::handleDollar() {
  Token Dollar = P.Tok;
  SourceLocation Loc = Dollar.getLocation();
  bool LeadingSpace = Dollar.hasLeadingSpace();
  StringRef Name = Dollar.is(tok::identifier)
                       ? Dollar.getIdentifierInfo()->getName()
                       : StringRef("$");
  consumeRaw();

  // ${e}
  if (Name == "$") {
    if (P.Tok.isNot(tok::l_brace) || P.Tok.hasLeadingSpace()) {
      P.Diag(Loc, diag::err_ti_dollar_expected_identifier);
      Invalid = true;
      return;
    }
    P.ConsumeBrace();
    addSlot(Loc, LeadingSpace, parseValueOperand(Loc, tok::r_brace));
    return;
  }

  // $name, or $a$b...: one interpolation per '$'. Clang lexes them as one
  // identifier.
  for (size_t Pos = 0; Pos != StringRef::npos;) {
    size_t End = Name.find('$', Pos + 1);
    StringRef Part = Name.slice(Pos + 1, End);
    SourceLocation PartLoc =
        Loc.isFileID() ? Loc.getLocWithOffset(Pos) : Loc;
    IdentifierInfo *II =
        Part.empty() ? nullptr : &P.PP.getIdentifierTable().get(Part);
    if (!II || isDigit(Part[0]) || II->isKeyword(P.getLangOpts())) {
      P.Diag(PartLoc, diag::err_ti_dollar_expected_identifier);
      Invalid = true;
    } else {
      UnqualifiedId Id;
      Id.setIdentifier(II, PartLoc.getLocWithOffset(Loc.isFileID() ? 1 : 0));
      CXXScopeSpec SS;
      ExprResult E = Actions.ActOnIdExpression(
          P.getCurScope(), SS, SourceLocation(), Id, /*IsCall=*/false,
          /*IsAddressOfOperand=*/false);
      addSlot(PartLoc, Pos == 0 && LeadingSpace,
              E.isInvalid() ? ExprError()
                            : build(InterpolationKind::Value, PartLoc, E.get()));
    }
    Pos = End;
  }
}

ExprResult TokenInjectionParser::LiteralParser::parse(SourceLocation OpLoc) {
  assert(P.Tok.is(tok::l_brace) && "not a token sequence literal");
  // Inside the braces, '>' and ':' are what they are in parentheses.
  GreaterThanIsOperatorScope G(P.GreaterThanIsOperator, true);
  ColonProtectionRAIIObject ColonProtection(P, false);

  // The tokens of the literal are data: 'import x;' at the start of a line in
  // it is three tokens, not a module directive of this translation unit
  // (rejected if the tokens are ever injected, T1-MODDECL). The lexer knows
  // it is in a literal (Preprocessor::noteLexedToken).
  SourceLocation LBraceLoc = P.ConsumeBrace();
  // The open braces of each literal level: this literal, then the nested
  // literals it is copying, innermost last.
  SmallVector<unsigned, 4> Braces{0};
  while (true) {
    unsigned Depth = Braces.size() - 1;
    if (P.Tok.is(tok::eof)) {
      P.Diag(LBraceLoc, diag::err_ti_literal_unclosed);
      return ExprError();
    }
    if (P.Tok.is(tok::r_brace)) {
      if (Braces.back() == 0) {
        if (Depth == 0)
          break;
        Braces.pop_back();
      } else {
        --Braces.back();
      }
      pushRaw();
      continue;
    }
    if (P.Tok.is(tok::l_brace)) {
      ++Braces.back();
      pushRaw();
      continue;
    }
    if (P.Tok.is(tok::caretcaret) && P.NextToken().is(tok::l_brace)) {
      pushRaw(); // '^^'
      pushRaw(); // '{'
      Braces.push_back(0);
      continue;
    }
    if (isSingleChar(P.Tok, '\\')) {
      handleBackslash(Depth);
      continue;
    }
    if (isDollarStart(P.Tok)) {
      if (Depth == 0)
        handleDollar();
      else
        pushRaw(); // the nested literal's
      continue;
    }
    // A preprocessing token that is no token of C++ ('#', '@', an
    // unterminated literal): an error, and dropped (as GCC), at any depth.
    if (std::optional<StrayToken> Stray =
            getStrayToken(P.Tok, P.PP.getSourceManager())) {
      P.Diag(P.Tok, diag::err_ti_stray_token)
          << Stray->Unterminated << Stray->Text;
      consumeRaw();
      continue;
    }
    pushRaw();
  }
  SourceLocation RBraceLoc = P.ConsumeBrace();
  if (Invalid)
    return ExprError();
  return Actions.TokenInjection().ActOnTokenSequenceLiteral(
      OpLoc, SourceRange(LBraceLoc, RBraceLoc), Toks, Pieces);
}

ExprResult
TokenInjectionParser::ParseTokenSequenceLiteral(SourceLocation OpLoc) {
  return LiteralParser(P).parse(OpLoc);
}
