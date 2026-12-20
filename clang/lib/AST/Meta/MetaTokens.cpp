//===--- MetaTokens.cpp - Token injection: token sequence builtins --------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Evaluation of __builtin_ti_token_seq, __builtin_ti_token_query and
// __builtin_ti_token_text (clang/include/clang/Basic/BuiltinsTokenInjection.td
// documents the operations), the builtins behind std::meta::token_sequence
// and std::meta::token (clang/lib/Headers/cxx/__meta/tokens.h). Calls are
// checked by clang/lib/Sema/SemaMetaTokens.cpp.
//
// <meta> checks the preconditions it documents and throws
// std::meta::exception itself; what is left for these builtins are errors in
// the arguments of id, str_lit and tokenize and in interpolated values, which
// are notes of a failed evaluation (failHard: the compiler emits no catch
// epilog after these builtins).
//
// Tokens these builtins make (value, entity, operator, punctuator, identifier
// and string literal tokens) have no source location and no leading space;
// substituting a piece for an interpolation slot (operation 0) gives them the
// location of the slot, and the first token of the piece the slot's spacing.
//
//===----------------------------------------------------------------------===//

#include "MetaEval.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Attr.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclOfTokens.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/MetaSema.h"
#include "clang/AST/ReflectionPreprocessor.h"
#include "clang/AST/SemaProxy.h"
#include "clang/AST/StmtTokenInjection.h"
#include "clang/AST/TokenInjectionDump.h"
#include "clang/AST/TokenInjectionSema.h"
#include "clang/AST/TokenSequence.h"
#include "clang/AST/TokenSequenceLexing.h"
#include "clang/Basic/Builtins.h"
#include "clang/Basic/CharInfo.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Basic/IdentifierTable.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Basic/TargetInfo.h"
#include "clang/Basic/TextOrigin.h"
#include "clang/Lex/Lexer.h"
#include "clang/Lex/LiteralSupport.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/Support/ConvertUTF.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/raw_ostream.h"
#include <cstring>
#include <iterator>

using namespace clang;
using namespace clang::meta;

//===----------------------------------------------------------------------===//
// Tables
//===----------------------------------------------------------------------===//

/// The token of each std::meta::punctuator enumerator, in enumerator order
/// (clang/lib/Headers/cxx/__meta/tokens.h).
static const tok::TokenKind PunctuatorKinds[] = {
    tok::l_brace,       tok::r_brace,
    tok::l_square,      tok::r_square,
    tok::l_paren,       tok::r_paren,
    tok::semi,          tok::colon,
    tok::ellipsis,      tok::question,
    tok::coloncolon,    tok::period,
    tok::periodstar,    tok::arrow,
    tok::arrowstar,     tok::tilde,
    tok::exclaim,       tok::plus,
    tok::minus,         tok::star,
    tok::slash,         tok::percent,
    tok::caret,         tok::caretcaret,
    tok::amp,           tok::pipe,
    tok::equal,         tok::plusequal,
    tok::minusequal,    tok::starequal,
    tok::slashequal,    tok::percentequal,
    tok::caretequal,    tok::ampequal,
    tok::pipeequal,     tok::equalequal,
    tok::exclaimequal,  tok::less,
    tok::greater,       tok::lessequal,
    tok::greaterequal,  tok::spaceship,
    tok::ampamp,        tok::pipepipe,
    tok::lessless,      tok::greatergreater,
    tok::lesslessequal, tok::greatergreaterequal,
    tok::plusplus,      tok::minusminus,
    tok::comma,         tok::hash,
    tok::hashhash,
};
static_assert(std::size(PunctuatorKinds) == 53,
              "one entry per std::meta::punctuator enumerator");

namespace {
/// The tokens of an operator function name.
struct OperatorTokens {
  tok::TokenKind Kinds[3];
  unsigned NumKinds;
};
} // namespace

/// The tokens of each std::meta::operators enumerator; entry I is the
/// enumerator of value I + 1 (the order of clang/lib/Headers/cxx/__meta/
/// names.h and OperatorIndices in clang/lib/AST/Meta/MetaNames.cpp).
static const OperatorTokens OperatorTable[] = {
    {{tok::kw_new}, 1},
    {{tok::kw_delete}, 1},
    {{tok::kw_new, tok::l_square, tok::r_square}, 3},
    {{tok::kw_delete, tok::l_square, tok::r_square}, 3},
    {{tok::kw_co_await}, 1},
    {{tok::l_paren, tok::r_paren}, 2},
    {{tok::l_square, tok::r_square}, 2},
    {{tok::arrow}, 1},
    {{tok::arrowstar}, 1},
    {{tok::tilde}, 1},
    {{tok::exclaim}, 1},
    {{tok::plus}, 1},
    {{tok::minus}, 1},
    {{tok::star}, 1},
    {{tok::slash}, 1},
    {{tok::percent}, 1},
    {{tok::caret}, 1},
    {{tok::amp}, 1},
    {{tok::pipe}, 1},
    {{tok::equal}, 1},
    {{tok::plusequal}, 1},
    {{tok::minusequal}, 1},
    {{tok::starequal}, 1},
    {{tok::slashequal}, 1},
    {{tok::percentequal}, 1},
    {{tok::caretequal}, 1},
    {{tok::ampequal}, 1},
    {{tok::pipeequal}, 1},
    {{tok::equalequal}, 1},
    {{tok::exclaimequal}, 1},
    {{tok::less}, 1},
    {{tok::greater}, 1},
    {{tok::lessequal}, 1},
    {{tok::greaterequal}, 1},
    {{tok::spaceship}, 1},
    {{tok::ampamp}, 1},
    {{tok::pipepipe}, 1},
    {{tok::lessless}, 1},
    {{tok::greatergreater}, 1},
    {{tok::lesslessequal}, 1},
    {{tok::greatergreaterequal}, 1},
    {{tok::plusplus}, 1},
    {{tok::minusminus}, 1},
    {{tok::comma}, 1},
};
static_assert(std::size(OperatorTable) == 44,
              "one entry per std::meta::operators enumerator");

/// The std::meta::operators value of a token of kind \p K (an operator that
/// is one token; alternative tokens have the kind of their primary
/// spelling), or 0.
static unsigned operatorOfKind(tok::TokenKind K) {
  for (unsigned I = 0; I != std::size(OperatorTable); ++I)
    if (OperatorTable[I].NumKinds == 1 && OperatorTable[I].Kinds[0] == K)
      return I + 1;
  return 0;
}

/// The std::meta::punctuator value of a token of kind \p K, or -1. A digraph
/// has the kind of its primary spelling.
static int punctuatorOfKind(tok::TokenKind K) {
  for (unsigned I = 0; I != std::size(PunctuatorKinds); ++I)
    if (PunctuatorKinds[I] == K)
      return I;
  return -1;
}

//===----------------------------------------------------------------------===//
// Making tokens
//===----------------------------------------------------------------------===//

/// A keyword or punctuator token of kind \p K, without a location.
static Token makeToken(ASTContext &C, tok::TokenKind K) {
  Token T;
  T.startToken();
  T.setKind(K);
  if (const char *KW = tok::getKeywordSpelling(K)) {
    T.setIdentifierInfo(&C.Idents.get(KW));
    T.setLength(std::strlen(KW));
  } else if (const char *P = tok::getPunctuatorSpelling(K)) {
    T.setLength(std::strlen(P));
  }
  return T;
}

/// An identifier token for \p II.
static Token makeIdentifierToken(IdentifierInfo &II) {
  Token T;
  T.startToken();
  T.setKind(tok::identifier);
  T.setIdentifierInfo(&II);
  T.setLength(II.getLength());
  return T;
}

/// A literal token of kind \p K spelled \p Spelling (copied into \p C).
static Token makeLiteralToken(ASTContext &C, tok::TokenKind K,
                              StringRef Spelling) {
  char *Data = new (C) char[Spelling.size()];
  std::memcpy(Data, Spelling.data(), Spelling.size());
  Token T;
  T.startToken();
  T.setKind(K);
  T.setLiteralData(Data);
  T.setLength(Spelling.size());
  return T;
}

/// The spelling of an ordinary string literal holding \p Str.
static std::string quoteString(StringRef Str) {
  std::string Out = "\"";
  for (unsigned char Ch : Str) {
    switch (Ch) {
    case '\\':
      Out += "\\\\";
      break;
    case '"':
      Out += "\\\"";
      break;
    case '\n':
      Out += "\\n";
      break;
    case '\t':
      Out += "\\t";
      break;
    case '\r':
      Out += "\\r";
      break;
    case '\a':
      Out += "\\a";
      break;
    case '\b':
      Out += "\\b";
      break;
    case '\f':
      Out += "\\f";
      break;
    case '\v':
      Out += "\\v";
      break;
    default:
      if (Ch < 0x20 || Ch == 0x7f) {
        // Three octal digits: an octal escape ends after three, so a digit
        // that follows does not join it (a hex escape would take it).
        Out += '\\';
        Out += char('0' + ((Ch >> 6) & 7));
        Out += char('0' + ((Ch >> 3) & 7));
        Out += char('0' + (Ch & 7));
      } else {
        Out += char(Ch);
      }
    }
  }
  Out += '"';
  return Out;
}

static const TokenSequence *makeSequence(ASTContext &C, ArrayRef<Token> Toks,
                                         bool MarkJoints = true) {
  return TokenSequence::create(C, Toks, MarkJoints);
}

/// The sequence of the tokens \p Toks that a function of <meta> made (id,
/// str_lit, the operator and punctuator tokens), located at the call of that
/// function the program made (P4380R1 section 2.11): a diagnostic in code
/// made of them points at that call.
static const TokenSequence *makeSequenceAtCall(MetaContext &Ctx,
                                               ArrayRef<Token> Toks) {
  SourceLocation Loc = Ctx.getMetafunctionCallRange().getBegin();
  SmallVector<Token, 4> Located(Toks);
  for (Token &T : Located)
    if (T.getLocation().isInvalid())
      T.setLocation(Loc);
  return makeSequence(Ctx.getASTContext(), Located);
}

static APValue reflect(const TokenSequence *TS) {
  return APValue(ReflectionValue::makeTokenSequence(TS));
}

//===----------------------------------------------------------------------===//
// Arguments
//===----------------------------------------------------------------------===//

/// Fails with "<builtin>: <op> is not a valid operation".
static bool failBadOperation(MetaContext &Ctx, int64_t Op) {
  Ctx.failHard(diag::note_ti_bad_token_operation)
      << Ctx.getBuiltinName() << std::to_string(Op);
  return false;
}

/// The sequence argument \p Arg: a std::meta::info reflecting a token
/// sequence, or a token_sequence or token object (whose first member is
/// that info).
static bool getSequence(MetaContext &Ctx, const MetaArg &Arg,
                        const TokenSequence *&Out) {
  const APValue *V = &Arg.getValue();
  if (V->isStruct() && V->getStructNumFields() != 0)
    V = &V->getStructField(0);
  if (V->isReflection()) {
    ReflectionValue R = V->getReflection();
    if (R.isTokenSequence()) {
      Out = R.castAsTokenSequence();
      return true;
    }
    Ctx.failHard(diag::note_ti_expected_token_sequence)
        << 1 << describeReflection(R);
    return false;
  }
  Ctx.failHard(diag::note_ti_expected_token_sequence) << 0;
  return false;
}

/// The one token of the sequence argument \p Arg.
static bool getOneToken(MetaContext &Ctx, const MetaArg &Arg,
                        const Token *&Out) {
  const TokenSequence *TS;
  if (!getSequence(Ctx, Arg, TS))
    return false;
  if (TS->size() != 1) {
    Ctx.failHard(diag::note_ti_expected_one_token) << TS->size();
    return false;
  }
  Out = &TS->tokens()[0];
  return true;
}

/// The kind of string literal a wide, UTF-16 or UTF-32 string of \p CharTy
/// makes; tok::unknown for another character type.
static tok::TokenKind wideStringKind(QualType CharTy) {
  if (CharTy->isWideCharType())
    return tok::wide_string_literal;
  if (CharTy->isChar16Type())
    return tok::utf16_string_literal;
  if (CharTy->isChar32Type())
    return tok::utf32_string_literal;
  return tok::unknown;
}

/// Appends to \p Out, in UTF-8, the \p Count code units of the wide, UTF-16
/// or UTF-32 string (\p K) argument \p I.
static bool appendWideString(MetaContext &Ctx, unsigned I, uint64_t Count,
                             tok::TokenKind K, std::string &Out) {
  uint32_t High = 0;
  for (uint64_t J = 0; J != Count; ++J) {
    APValue Elem;
    if (!Ctx.readElement(I, J, Elem))
      return false;
    uint32_t U = Elem.getInt().getZExtValue();
    // A surrogate pair of UTF-16.
    if (K == tok::utf16_string_literal && U >= 0xD800 && U <= 0xDBFF) {
      High = U;
      continue;
    }
    if (High && U >= 0xDC00 && U <= 0xDFFF)
      U = 0x10000 + ((High - 0xD800) << 10) + (U - 0xDC00);
    High = 0;
    char Buf[UNI_MAX_UTF8_BYTES_PER_CODE_POINT];
    char *End = Buf;
    if (!llvm::ConvertCodePointToUTF8(U, End)) {
      Ctx.failHard(diag::note_ti_bad_string_kind);
      return false;
    }
    Out.append(Buf, End);
  }
  return true;
}

/// Appends to \p Out the string piece Args[I], a pointer to its first
/// character followed by its length (Args[I + 1]). With \p StrKind
/// (str_lit), a wide, UTF-16 or UTF-32 string is a piece too, written in
/// UTF-8, and \p StrKind is the kind of string literal it makes (one kind
/// in all).
static bool appendStringPiece(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                              unsigned I, unsigned End, tok::TokenKind *StrKind,
                              std::string &Out) {
  QualType T = Args[I].getType();
  QualType CharTy = T->getPointeeType().getUnqualifiedType();
  tok::TokenKind K = wideStringKind(CharTy);
  if (K != tok::unknown) {
    if (!StrKind || (*StrKind != tok::string_literal && *StrKind != K)) {
      Ctx.failHard(diag::note_ti_bad_string_kind);
      return false;
    }
  } else if (!CharTy->isCharType() && !CharTy->isChar8Type()) {
    Ctx.failHard(diag::note_ti_bad_piece);
    return false;
  }
  if (I + 1 == End || !Args[I + 1].getType()->isIntegerType())
    return failBadOperation(Ctx, Args[0].getInt().getSExtValue());
  if (Args[I].getValue().isNullPointer()) {
    Ctx.failHard(diag::note_ti_cannot_become_token) << T;
    return false;
  }
  uint64_t Count = Args[I + 1].getInt().getZExtValue();
  if (K == tok::unknown)
    return Ctx.readString(I, Count, Out);
  *StrKind = K;
  return appendWideString(Ctx, I, Count, K, Out);
}

/// Concatenates the pieces Args[First, End) of id, str_lit and tokenize into
/// \p Out. <meta> passes a string as a pointer to its first character (char
/// or char8_t) followed by its length, and anything else as it is: integers
/// are written in decimal; other values are errors. Sets \p FirstIsString
/// if the first piece is a string. \p StrKind: as for appendStringPiece.
static bool concatPieces(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                         unsigned First, std::string &Out, bool &FirstIsString,
                         tok::TokenKind *StrKind = nullptr,
                         unsigned End = ~0u) {
  FirstIsString = false;
  End = std::min<size_t>(End, Args.size());
  for (unsigned I = First; I < End; ++I) {
    QualType T = Args[I].getType();
    bool IsString = T->isPointerType();
    if (IsString) {
      if (!appendStringPiece(Ctx, Args, I, End, StrKind, Out))
        return false;
    } else if (T->isNullPtrType()) {
      Ctx.failHard(diag::note_ti_cannot_become_token) << T;
      return false;
    } else if (T->isIntegerType() && !T->isBooleanType()) {
      Out += llvm::toString(Args[I].getInt(), 10);
    } else {
      Ctx.failHard(diag::note_ti_bad_piece);
      return false;
    }
    if (I == First)
      FirstIsString = IsString;
    // A string piece is two arguments.
    I += IsString;
  }
  return true;
}

//===----------------------------------------------------------------------===//
// __builtin_ti_token_seq
//===----------------------------------------------------------------------===//

/// 0 (raw, s1, ..., sN): the tokens of raw with slot I replaced by sI.
static bool evaluateSubstitute(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                               APValue &Result) {
  const TokenSequence *Raw;
  if (!getSequence(Ctx, Args[1], Raw))
    return false;
  SmallVector<Token, 32> Out;
  Out.reserve(Raw->size());
  // For each token of Out: 0 if written in the literal, else the number of
  // the interpolation it comes from.
  SmallVector<unsigned, 32> From;
  unsigned Next = 2;
  for (const Token &Slot : Raw->tokens()) {
    if (!CXXTokenSequenceExpr::isInterpolationSlot(Slot)) {
      Out.push_back(Slot);
      From.push_back(0);
      continue;
    }
    if (Next == Args.size())
      return failBadOperation(Ctx, 0);
    const TokenSequence *Piece;
    if (!getSequence(Ctx, Args[Next++], Piece))
      return false;
    size_t Begin = Out.size();
    Out.append(Piece->tokens().begin(), Piece->tokens().end());
    From.resize(Out.size(), Next - 2);
    for (size_t I = Begin; I != Out.size(); ++I) {
      Token &T = Out[I];
      if (T.getLocation().isInvalid()) {
        T.setLocation(Slot.getLocation());
        if (T.isAnnotation())
          T.setAnnotationEndLoc(Slot.getLocation());
      }
    }
    if (Begin != Out.size())
      Out[Begin].setFlagValue(Token::LeadingSpace, Slot.hasLeadingSpace());
  }
  if (Next != Args.size())
    return failBadOperation(Ctx, 0);
  // is_joint: tokens written in the literal as in the source; those of one
  // interpolated sequence as they were in it; never across an interpolation.
  ASTContext &C = Ctx.getASTContext();
  for (size_t I = 0, N = Out.size(); I != N; ++I) {
    bool Joint;
    if (I + 1 == N || From[I] != From[I + 1])
      Joint = false;
    else if (From[I] == 0)
      Joint = TokenSequence::followsDirectly(C, Out[I], Out[I + 1]);
    else
      continue;
    Out[I].setFlagValue(Token::JointWithNext, Joint);
  }
  Result = reflect(makeSequence(C, Out, /*MarkJoints=*/false));
  return true;
}

/// 4 (v): a value token.
static bool evaluateValueToken(MetaContext &Ctx, const MetaArg &Arg,
                               APValue &Result) {
  ASTContext &C = Ctx.getASTContext();
  QualType T = Arg.getType().getUnqualifiedType();
  // Arithmetic and enumeration values. Strings become string literal tokens
  // in <meta> (str_lit); other types are not supported as values (yet).
  if (Arg.isGLValue() || !(T->isArithmeticType() || T->isEnumeralType())) {
    Ctx.failHard(diag::note_ti_cannot_become_token) << T;
    return false;
  }
  Token Tok =
      TokenSequence::makeBoundToken(C, T, Arg.getValue(), SourceLocation());
  Result = reflect(makeSequence(C, Tok));
  return true;
}

/// 8 (pieces...): id.
static bool evaluateIdentifier(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                               APValue &Result) {
  ASTContext &C = Ctx.getASTContext();
  std::string Name;
  bool FirstIsString;
  if (!concatPieces(Ctx, Args, 1, Name, FirstIsString))
    return false;
  if (Args.size() > 1 && !FirstIsString) {
    Ctx.failHard(diag::note_ti_first_piece_not_string);
    return false;
  }
  auto IsWordChar = [](unsigned char Ch, bool Start) {
    if (Ch >= 0x80)
      return true;
    return Start ? isAsciiIdentifierStart(Ch, /*AllowDollar=*/true)
                 : isAsciiIdentifierContinue(Ch, /*AllowDollar=*/true);
  };
  bool Valid = !Name.empty();
  for (size_t I = 0; Valid && I != Name.size(); ++I)
    Valid = IsWordChar(Name[I], I == 0);
  IdentifierInfo *II = Valid ? &C.Idents.get(Name) : nullptr;
  if (II &&
      (II->isKeyword(Ctx.getLangOpts()) || II->isCPlusPlusOperatorKeyword() ||
       II->getTokenID() != tok::identifier))
    Valid = false;
  // An error of the program (a keyword is not an identifier): an exception.
  if (!Valid) {
    Ctx.fail(diag::note_ti_invalid_identifier) << Name;
    return false;
  }
  Result = reflect(makeSequenceAtCall(Ctx, makeIdentifierToken(*II)));
  return true;
}

/// A stray token in the text of tokenize (lexTokenText's OnStray).
static bool onStrayToken(MetaContext &Ctx, StringRef Text,
                         const StrayToken &Stray);

bool meta::lexTextAtCall(MetaContext &Ctx, StringRef Text, StringRef BufferName,
                         SmallVectorImpl<Token> &Out) {
  ASTContext &C = Ctx.getASTContext();
  return lexTokenText(
      C, Text, BufferName, Ctx.getLoc(), Out,
      [&](const StrayToken &Stray) { return onStrayToken(Ctx, Text, Stray); });
}

static bool onStrayToken(MetaContext &Ctx, StringRef Text,
                         const StrayToken &Stray) {
  ASTContext &C = Ctx.getASTContext();
  // An error at the call, and the token is dropped.
  SourceLocation Loc;
  switch (Ctx.getRecoverableErrorMode(Loc)) {
  case MetaContext::RecoverableErrorMode::Report:
    C.getDiagnostics().Report(Loc, diag::err_ti_stray_token)
        << Stray.Unterminated << Stray.Text;
    return true;
  case MetaContext::RecoverableErrorMode::Silent:
    return true;
  case MetaContext::RecoverableErrorMode::Fail:
    Ctx.failHard(diag::note_ti_tokenize_failed)
        << Text << Stray.Unterminated << Stray.Text;
    return false;
  }
  llvm_unreachable("unknown recoverable error mode");
}

/// 10 (pieces...): tokenize, without preprocessing.
static bool evaluateTokenize(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                             APValue &Result) {
  std::string Text;
  bool FirstIsString;
  if (!concatPieces(Ctx, Args, 1, Text, FirstIsString))
    return false;
  SmallVector<Token, 16> Toks;
  if (!lexTextAtCall(Ctx, Text, "<tokenize>", Toks))
    return false;
  Result = reflect(makeSequence(Ctx.getASTContext(), Toks));
  return true;
}

/// 21 (file, n, line, column, pieces...): tokenize with a text_origin: each run
/// of text pieces is lexed once, at the position where it starts in file[0, n)
/// from line:column on; a reflection piece is the token \(r) inserts, at the
/// position where it stands. The buffers are included at the call, where the
/// note of their diagnostics goes.
static bool evaluateTokenizeAt(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                               APValue &Result) {
  ASTContext &C = Ctx.getASTContext();
  TextOrigin At;
  bool FirstIsString;
  if (!concatPieces(Ctx, Args, 1, At.File, FirstIsString, nullptr, 3))
    return false;
  At.Line = std::max<uint64_t>(Args[3].getInt().getZExtValue(), 1);
  At.Column = std::max<uint64_t>(Args[4].getInt().getZExtValue(), 1);
  SourceLocation Call = Ctx.getMetafunctionCallRange().getBegin();
  if (Call.isInvalid())
    Call = Ctx.getLoc();
  SmallVector<Token, 16> Toks;
  unsigned Begin = 5;
  for (unsigned I = 5; I <= Args.size(); ++I) {
    bool Reflection = I != Args.size() && Args[I].getValue().isReflection() &&
                      Args[I].getType()->isMetaInfoType();
    if (I != Args.size() && !Reflection)
      continue;
    if (I > Begin) {
      std::string Text;
      if (!concatPieces(Ctx, Args, Begin, Text, FirstIsString, nullptr, I))
        return false;
      if (!lexTokenTextAt(C, Text, At, Call, Toks,
                          [&](const StrayToken &Stray) {
                            return onStrayToken(Ctx, Text, Stray);
                          }))
        return false;
      At = advanceTextOrigin(At, Text);
    }
    if (Reflection)
      Toks.push_back(TokenSequence::makeBoundToken(
          C, C.MetaInfoTy, Args[I].getValue(), makeTextOriginLoc(C, At, Call)));
    Begin = I + 1;
  }
  Result = reflect(makeSequence(C, Toks));
  return true;
}

/// 14 (s, kind, msg...): error_at, warning_at, note_at (kind 0, 1, 2): the
/// diagnostic at the first token of s where that token
/// was written in a source file (a token of a ^^{ } literal or of a macro
/// argument), otherwise (an empty sequence, tokens made by tokenize, id, a
/// value token) at the evaluation. Reported only by an evaluation that
/// reports its diagnostics; error_at makes the program ill-formed and the
/// evaluation goes on, so that several errors can be reported.
static bool evaluateDiagAt(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                           APValue &Result) {
  ASTContext &C = Ctx.getASTContext();
  const TokenSequence *S;
  if (!getSequence(Ctx, Args[1], S))
    return false;
  int64_t Kind = Args[2].getInt().getSExtValue();
  if (Kind < 0 || Kind > 2)
    return failBadOperation(Ctx, Args[0].getInt().getSExtValue());
  std::string Msg;
  bool FirstIsString;
  if (!concatPieces(Ctx, Args, 3, Msg, FirstIsString))
    return false;

  SourceLocation Loc;
  switch (Ctx.getRecoverableErrorMode(Loc)) {
  case MetaContext::RecoverableErrorMode::Report:
    break;
  case MetaContext::RecoverableErrorMode::Silent:
    Result = APValue(ReflectionValue());
    return true;
  case MetaContext::RecoverableErrorMode::Fail:
    // An evaluation that does not report: an error ends it (the one that
    // reports follows), a warning or note is dropped.
    if (Kind == 0) {
      Ctx.failHard(diag::note_ti_meta_diag_at) << Msg;
      return false;
    }
    Result = APValue(ReflectionValue());
    return true;
  }

  const SourceManager &SM = C.getSourceManager();
  if (!S->empty()) {
    SourceLocation TokLoc = S->tokens().front().getLocation();
    FileID FID = SM.getFileID(SM.getSpellingLoc(TokLoc));
    if (TokLoc.isValid() &&
        (SM.getFileEntryRefForID(FID) || isTextOriginBuffer(SM, FID)))
      Loc = TokLoc;
  }
  DiagnosticsEngine &Diags = C.getDiagnostics();
  switch (Kind) {
  case 0:
    Diags.Report(Loc, diag::err_ti_meta_diag_at) << Msg;
    break;
  case 1:
    Diags.Report(Loc, diag::warn_ti_meta_diag_at) << Msg;
    break;
  default:
    // A note of its own, not one trailing an ignored diagnostic.
    Diags.setLastDiagnosticIgnored(false);
    Diags.Report(Loc, diag::note_ti_meta_diag_at) << Msg;
    break;
  }
  Result = APValue(ReflectionValue());
  return true;
}

static bool literalTokenValue(MetaContext &Ctx, const Token &T,
                              APValue &Result);

//===----------------------------------------------------------------------===//
// The tokens after a block or a macro call
//===----------------------------------------------------------------------===//

/// The input place \p Arg, or null after a note.
static const ReflectedPreprocessorPart *getInputPlace(MetaContext &Ctx,
                                                      const MetaArg &Arg) {
  ReflectionValue R = Arg.getReflection();
  if (R.isPreprocessor() && R.castAsPreprocessor()->getPart() ==
                                ReflectedPreprocessorPart::InputPlace)
    return R.castAsPreprocessor();
  Ctx.failHard(diag::note_ti_input) << 0;
  return nullptr;
}

/// The token at \p Offset of \p Session: false after a note if the session
/// cannot be read; \p End at the end of the input.
static bool readInput(MetaContext &Ctx, TokenInjectionSema *TIS,
                      unsigned Session, unsigned Offset, Token &Tok,
                      bool &End) {
  End = false;
  switch (TIS->inputToken(Session, Offset, Tok)) {
  case TokenInjectionSema::InputRead::Token:
    return true;
  case TokenInjectionSema::InputRead::End:
    End = true;
    return true;
  case TokenInjectionSema::InputRead::Gone:
    Ctx.failHard(diag::note_ti_input) << 1;
    return false;
  }
  llvm_unreachable("unknown input result");
}

/// The host of the evaluation's effects; null where the evaluation may have
/// none (speculation, potential constant expression checks, folding), after
/// a note only in the classic evaluator, which cannot have them.
static TokenInjectionSema *getEffectsHost(MetaContext &Ctx) {
  TokenInjectionSema *TIS = Ctx.getEffectsHost();
  if (!TIS && Ctx.getEvaluatorKind() == EvaluatorKind::Classic)
    Ctx.failUnsupported();
  return TIS;
}

/// The consteval block or decorator run whose evaluation calls \p Name;
/// none, after a note, for a call from anywhere else.
static InjectionSource getInjectionSource(MetaContext &Ctx, StringRef Name) {
  InjectionSource Source = Ctx.getSemaProxy()->getInjectionSource();
  if (!Source)
    Ctx.failHard(diag::note_ti_inject_outside_block) << Name;
  return Source;
}

/// 19 (p, q): tokens_between, the tokens of the input from p up to q.
static bool evaluateTokensBetween(MetaContext &Ctx, TokenInjectionSema *TIS,
                                  const ReflectedPreprocessorPart *P,
                                  const MetaArg &To, APValue &Result) {
  const ReflectedPreprocessorPart *Q = getInputPlace(Ctx, To);
  if (!Q)
    return false;
  unsigned Session = P->getInputSession();
  if (Q->getInputSession() != Session) {
    Ctx.failHard(diag::note_ti_input) << 0;
    return false;
  }
  if (Q->getInputOffset() < P->getInputOffset()) {
    Ctx.failHard(diag::note_ti_input) << 4;
    return false;
  }
  SmallVector<Token, 16> Toks;
  Token Tok;
  bool End;
  for (unsigned I = P->getInputOffset(), E = Q->getInputOffset(); I != E; ++I) {
    if (!readInput(Ctx, TIS, Session, I, Tok, End))
      return false;
    if (End)
      break;
    Toks.push_back(Tok);
  }
  Result = reflect(makeSequence(Ctx.getASTContext(), Toks));
  return true;
}

/// skip_group: the offset after the bracketed group whose opening bracket
/// \p Open is at \p Next - 1 of \p Session. The end of the input is the
/// closing bracket around the call, so the group is closed before it.
static bool skipGroup(MetaContext &Ctx, TokenInjectionSema *TIS,
                      unsigned Session, const Token &Open, unsigned &Next) {
  if (!Open.isOneOf(tok::l_paren, tok::l_square, tok::l_brace)) {
    Ctx.failHard(diag::note_ti_input) << 3;
    return false;
  }
  Token Tok;
  bool End;
  for (unsigned Depth = 1; Depth; ++Next) {
    if (!readInput(Ctx, TIS, Session, Next, Tok, End))
      return false;
    if (End)
      break;
    if (Tok.isOneOf(tok::l_paren, tok::l_square, tok::l_brace))
      ++Depth;
    else if (Tok.isOneOf(tok::r_paren, tok::r_square, tok::r_brace))
      --Depth;
  }
  return true;
}

/// 15-19: current_input, token_at, next_input, skip_group, tokens_between.
static bool evaluateInput(MetaContext &Ctx, int64_t Op, ArrayRef<MetaArg> Args,
                          APValue &Result) {
  ASTContext &C = Ctx.getASTContext();
  TokenInjectionSema *TIS = getEffectsHost(Ctx);
  if (!TIS)
    return false;
  if (Op == 15) {
    InjectionSource Source = getInjectionSource(Ctx, "current_input");
    if (!Source)
      return false;
    Result =
        APValue(ReflectionValue::makePreprocessor(TIS->currentInput(Source)));
    return true;
  }
  const ReflectedPreprocessorPart *P = getInputPlace(Ctx, Args[1]);
  if (!P)
    return false;
  if (Op == 19)
    return evaluateTokensBetween(Ctx, TIS, P, Args[2], Result);
  unsigned Session = P->getInputSession(), Offset = P->getInputOffset();
  Token Tok;
  bool End;
  if (!readInput(Ctx, TIS, Session, Offset, Tok, End))
    return false;
  if (Op == 16) {
    Result = reflect(End ? makeSequence(C, {}) : makeSequence(C, Tok));
    return true;
  }
  if (End) {
    Ctx.failHard(diag::note_ti_input) << 2;
    return false;
  }
  unsigned Next = Offset + 1;
  if (Op == 18 && !skipGroup(Ctx, TIS, Session, Tok, Next))
    return false;
  Result = APValue(
      ReflectionValue::makePreprocessor(TIS->inputPlace(Session, Next)));
  return true;
}

/// inject 5 (p): queue_resume_at.
static bool evaluateQueueResumeAt(MetaContext &Ctx, ArrayRef<MetaArg> Args) {
  const ReflectedPreprocessorPart *P = getInputPlace(Ctx, Args[1]);
  if (!P)
    return false;
  TokenInjectionSema *TIS = getEffectsHost(Ctx);
  if (!TIS)
    return false;
  InjectionSource Source = getInjectionSource(Ctx, "queue_resume_at");
  if (!Source)
    return false;
  unsigned Session = TIS->currentInput(Source)->getInputSession();
  if (P->getInputSession() != Session) {
    Ctx.failHard(diag::note_ti_input) << 5;
    return false;
  }
  // The removed tokens have paired brackets.
  int Depth = 0;
  Token Tok;
  bool End;
  for (unsigned I = 0, E = P->getInputOffset(); I != E; ++I) {
    if (!readInput(Ctx, TIS, Session, I, Tok, End))
      return false;
    if (End)
      break;
    if (Tok.isOneOf(tok::l_paren, tok::l_square, tok::l_brace))
      ++Depth;
    else if (Tok.isOneOf(tok::r_paren, tok::r_square, tok::r_brace) &&
             --Depth < 0)
      break;
  }
  if (Depth) {
    Ctx.failHard(diag::note_ti_input) << 6;
    return false;
  }
  // The compiler resumes reading at the place: it is readable (not past the
  // end of a default member initializer's input, where the class's parse has
  // read on).
  if (!End && !readInput(Ctx, TIS, Session, P->getInputOffset(), Tok, End))
    return false;
  if (Session)
    TIS->queueResumeAt(Source, Session, P->getInputOffset(),
                       Ctx.getMetafunctionCallRange());
  return true;
}

namespace {
/// Writes the tokens that declare an entity as decl_of gives them.
class DeclTokens {
  ASTContext &C;
  PrintingPolicy Policy;
  SmallVectorImpl<Token> &Toks;
  llvm::function_ref<bool(StringRef, SmallVectorImpl<Token> &)> Lex;
  llvm::function_ref<const TokenSequence *(const ParmVarDecl *)> Unparsed;
  /// Whether all the text written so far could be lexed.
  bool Lexed = true;

public:
  DeclTokens(
      ASTContext &C, SmallVectorImpl<Token> &Toks,
      llvm::function_ref<bool(StringRef, SmallVectorImpl<Token> &)> Lex,
      llvm::function_ref<const TokenSequence *(const ParmVarDecl *)> Unparsed)
      : C(C), Policy(C.getPrintingPolicy()), Toks(Toks), Lex(Lex),
        Unparsed(Unparsed) {}

  DeclOfResult done() const {
    return Lexed ? DeclOfResult::Ok : DeclOfResult::NotLexed;
  }

  DeclOfResult type(const APValue &V, QualType T);
  DeclOfResult namespaceOrAlias(const Decl *D);
  DeclOfResult templateOf(const TemplateDecl *TD);
  DeclOfResult declaration(const APValue &V, const ValueDecl *D);

private:
  void key(tok::TokenKind K) { Toks.push_back(makeToken(C, K)); }
  void keys(std::initializer_list<tok::TokenKind> Ks) {
    for (tok::TokenKind K : Ks)
      key(K);
  }
  void entity(const APValue &E) {
    Toks.push_back(
        TokenSequence::makeBoundToken(C, C.MetaInfoTy, E, SourceLocation()));
  }
  void ident(const IdentifierInfo *II) {
    Toks.push_back(makeIdentifierToken(*const_cast<IdentifierInfo *>(II)));
  }
  void text(StringRef S);
  void typeToken(QualType T);
  void expression(const Expr *E);
  void attributes(const Decl *D);
  void qualifier(const Decl *D);
  void name(const NamedDecl *ND, const APValue *Specialization);
  void record(const CXXRecordDecl *RD, const APValue *Specialization);
  void enumeration(const EnumDecl *ED);
  void variable(const VarDecl *VD, const APValue *Specialization);
  void field(const FieldDecl *FD);
  void function(const FunctionDecl *FD, bool OutOfLine);
  void functionSpecifiers(const FunctionDecl *FD);
  void returnType(const FunctionDecl *FD);
  void templateArguments(const TemplateArgumentList &Args);
  void parameter(const ParmVarDecl *PVD);
  void functionQualifiers(const FunctionDecl *FD);
};
} // namespace

/// Text the declaration wrote (an attribute, a default argument, a template
/// head), as tokens.
void DeclTokens::text(StringRef S) {
  SmallVector<Token, 8> Spelled;
  if (!Lex(S, Spelled))
    Lexed = false;
  Toks.append(Spelled.begin(), Spelled.end());
}

/// A type: an entity token, or for a dependent type (of a template's
/// parameters) its spelling, so that the names are those of the template
/// head the tokens are parsed after.
void DeclTokens::typeToken(QualType T) {
  if (T->isDependentType())
    text(T.getAsString(Policy));
  else
    entity(APValue(ReflectionValue::makeType(T)));
}

void DeclTokens::expression(const Expr *E) {
  std::string S;
  llvm::raw_string_ostream OS(S);
  E->printPretty(OS, nullptr, Policy);
  text(S);
}

/// The attributes the declaration wrote ([[nodiscard]], __attribute__((x))).
void DeclTokens::attributes(const Decl *D) {
  for (const Attr *A : D->attrs()) {
    if (A->isImplicit() || A->isInherited() || isa<CXX26AnnotationAttr>(A))
      continue;
    if (!A->isCXX11Attribute() && !A->isC23Attribute() &&
        !A->isGNUAttribute() && !A->isDeclspecAttribute())
      continue;
    std::string S;
    llvm::raw_string_ostream OS(S);
    A->printPretty(OS, Policy);
    text(S);
  }
}

/// A member declared outside its class or namespace (S::f, B<int>::h): its
/// scope as an entity token and '::', so that the name is qualified as
/// written there, '[: ^^B<int> :]::h'.
void DeclTokens::qualifier(const Decl *D) {
  const DeclContext *DC = D->getDeclContext();
  if (const auto *RD = dyn_cast<CXXRecordDecl>(DC))
    entity(APValue(ReflectionValue::makeType(
        C.getTypeDeclType(static_cast<const TypeDecl *>(RD)))));
  else
    entity(APValue(ReflectionValue::makeNamespace(cast<Decl>(DC))));
  key(tok::coloncolon);
}

/// The name: an entity token for a class or variable template
/// specialization, which has no identifier of its own; a function template
/// specialization is declared by its name.
void DeclTokens::name(const NamedDecl *ND, const APValue *Specialization) {
  if (Specialization) {
    entity(*Specialization);
    return;
  }
  DeclarationName DN = ND->getDeclName();
  switch (DN.getNameKind()) {
  case DeclarationName::Identifier:
    ident(DN.getAsIdentifierInfo());
    return;
  case DeclarationName::CXXConstructorName:
    ident(cast<CXXRecordDecl>(ND->getDeclContext())->getIdentifier());
    return;
  case DeclarationName::CXXDestructorName:
    key(tok::tilde);
    ident(cast<CXXRecordDecl>(ND->getDeclContext())->getIdentifier());
    return;
  case DeclarationName::CXXConversionFunctionName:
    key(tok::kw_operator);
    typeToken(DN.getCXXNameType());
    return;
  default:
    text(DN.getAsString());
    return;
  }
}

void DeclTokens::record(const CXXRecordDecl *RD,
                        const APValue *Specialization) {
  switch (RD->getTagKind()) {
  case TagTypeKind::Class:
    key(tok::kw_class);
    break;
  case TagTypeKind::Union:
    key(tok::kw_union);
    break;
  default:
    key(tok::kw_struct);
    break;
  }
  attributes(RD);
  name(RD, Specialization);
}

void DeclTokens::enumeration(const EnumDecl *ED) {
  key(tok::kw_enum);
  if (ED->isScoped())
    key(ED->isScopedUsingClassTag() ? tok::kw_class : tok::kw_struct);
  attributes(ED);
  name(ED, nullptr);
  if (ED->getIntegerTypeSourceInfo()) {
    key(tok::colon);
    typeToken(ED->getIntegerType());
  }
}

void DeclTokens::variable(const VarDecl *VD, const APValue *Specialization) {
  attributes(VD);
  if (VD->isConstexpr())
    key(tok::kw_constexpr);
  if (VD->hasAttr<ConstInitAttr>())
    key(tok::kw_constinit);
  if (VD->isInlineSpecified())
    key(tok::kw_inline);
  if (VD->getStorageClass() == SC_Static)
    key(tok::kw_static);
  else if (VD->getStorageClass() == SC_Extern)
    key(tok::kw_extern);
  if (VD->getTSCSpec() == TSCS_thread_local)
    key(tok::kw_thread_local);
  QualType T = VD->getType();
  if (VD->isConstexpr() && T.isLocalConstQualified())
    T.removeLocalConst();
  typeToken(T);
  if (!Specialization && VD->isOutOfLine())
    qualifier(VD);
  name(VD, Specialization);
}

void DeclTokens::field(const FieldDecl *FD) {
  attributes(FD);
  if (FD->isMutable())
    key(tok::kw_mutable);
  typeToken(FD->getType());
  if (FD->getIdentifier())
    ident(FD->getIdentifier());
  if (FD->isBitField()) {
    key(tok::colon);
    if (FD->getBitWidth()->isValueDependent())
      expression(FD->getBitWidth());
    else
      text(std::to_string(FD->getBitWidthValue()));
  }
}

/// The specifiers before a function's return type.
void DeclTokens::functionSpecifiers(const FunctionDecl *FD) {
  const auto *MD = dyn_cast<CXXMethodDecl>(FD);
  attributes(FD);
  if (FD->getFriendObjectKind() != Decl::FOK_None)
    key(tok::kw_friend);
  if (MD && MD->isStatic())
    key(tok::kw_static);
  if (MD && MD->isVirtualAsWritten())
    key(tok::kw_virtual);
  if (FD->isConsteval())
    key(tok::kw_consteval);
  else if (FD->isConstexprSpecified())
    key(tok::kw_constexpr);
  if (FD->isInlineSpecified())
    key(tok::kw_inline);
  if (ExplicitSpecifier::getFromDecl(const_cast<FunctionDecl *>(FD))
          .isExplicit())
    key(tok::kw_explicit);
}

/// The return type as declared: auto and decltype(auto) as written.
/// Constructors, destructors and conversion functions have none.
void DeclTokens::returnType(const FunctionDecl *FD) {
  if (isa<CXXConstructorDecl, CXXDestructorDecl, CXXConversionDecl>(FD))
    return;
  QualType RT = FD->getDeclaredReturnType();
  const auto *AT = dyn_cast<AutoType>(RT.getTypePtr());
  if (!AT || RT.hasLocalQualifiers())
    typeToken(RT);
  else if (AT->isDecltypeAuto())
    keys({tok::kw_decltype, tok::l_paren, tok::kw_auto, tok::r_paren});
  else
    key(tok::kw_auto);
}

/// The template arguments of a function template specialization: a type as
/// an entity token, another argument as printed.
void DeclTokens::templateArguments(const TemplateArgumentList &Args) {
  key(tok::less);
  for (unsigned I = 0, N = Args.size(); I != N; ++I) {
    if (I)
      key(tok::comma);
    const TemplateArgument &A = Args.get(I);
    if (A.getKind() == TemplateArgument::Type) {
      typeToken(A.getAsType());
      continue;
    }
    std::string S;
    llvm::raw_string_ostream OS(S);
    A.print(Policy, OS, /*IncludeType=*/true);
    text(S);
  }
  key(tok::greater);
}

void DeclTokens::parameter(const ParmVarDecl *PVD) {
  attributes(PVD);
  if (PVD->isExplicitObjectParameter())
    key(tok::kw_this);
  typeToken(PVD->getType());
  if (const IdentifierInfo *II = PVD->getIdentifier())
    ident(II);
  // A default argument this declaration wrote (one it inherits from an
  // earlier declaration may not be written again); one not parsed yet (in
  // its class, or waiting for the function's decorators) as written.
  if (PVD->hasInheritedDefaultArg())
    return;
  if (PVD->hasDefaultArg() && !PVD->hasUnparsedDefaultArg()) {
    key(tok::equal);
    expression(PVD->hasUninstantiatedDefaultArg()
                   ? PVD->getUninstantiatedDefaultArg()
                   : PVD->getDefaultArg());
  } else if (const TokenSequence *Written =
                 Unparsed ? Unparsed(PVD) : nullptr) {
    key(tok::equal);
    Toks.append(Written->tokens().begin(), Written->tokens().end());
  }
}

/// What follows a function's parameters: the cv- and ref-qualifiers of an
/// implicit object member function, and the exception specification.
void DeclTokens::functionQualifiers(const FunctionDecl *FD) {
  const auto *MD = dyn_cast<CXXMethodDecl>(FD);
  if (MD && MD->isImplicitObjectMemberFunction()) {
    if (MD->isConst())
      key(tok::kw_const);
    if (MD->isVolatile())
      key(tok::kw_volatile);
    if (MD->getRefQualifier() == RQ_LValue)
      key(tok::amp);
    else if (MD->getRefQualifier() == RQ_RValue)
      key(tok::ampamp);
  }
  const auto *FPT = FD->getType()->getAs<FunctionProtoType>();
  if (!FPT)
    return;
  switch (FPT->getExceptionSpecType()) {
  case EST_BasicNoexcept:
  case EST_NoexceptTrue:
  case EST_DynamicNone:
    key(tok::kw_noexcept);
    break;
  case EST_NoexceptFalse:
    keys({tok::kw_noexcept, tok::l_paren, tok::kw_false, tok::r_paren});
    break;
  default:
    break;
  }
}

void DeclTokens::function(const FunctionDecl *FD, bool OutOfLine) {
  functionSpecifiers(FD);
  returnType(FD);
  if (OutOfLine)
    qualifier(FD);
  name(FD, nullptr);
  if (const TemplateArgumentList *Args = FD->getTemplateSpecializationArgs())
    templateArguments(*Args);
  key(tok::l_paren);
  for (unsigned I = 0, N = FD->getNumParams(); I != N; ++I) {
    if (I)
      key(tok::comma);
    parameter(FD->getParamDecl(I));
  }
  if (FD->isVariadic()) {
    if (FD->getNumParams())
      key(tok::comma);
    key(tok::ellipsis);
  }
  key(tok::r_paren);
  functionQualifiers(FD);
}

/// A type the reflection \p V reflects: an alias, a class or an enumeration.
DeclOfResult DeclTokens::type(const APValue &V, QualType T) {
  if (const auto *TST = T->getAs<TemplateSpecializationType>();
      TST && TST->isTypeAlias()) {
    key(tok::kw_using);
    entity(V);
  } else if (const auto *TT = T->getAs<TypedefType>()) {
    key(tok::kw_using);
    ident(TT->getDecl()->getIdentifier());
  } else if (const CXXRecordDecl *RD = T->getAsCXXRecordDecl()) {
    record(RD, isa<ClassTemplateSpecializationDecl>(RD) ? &V : nullptr);
  } else if (const auto *ET = T->getAs<EnumType>()) {
    enumeration(ET->getDecl());
  } else {
    return DeclOfResult::NotDeclaration;
  }
  return done();
}

DeclOfResult DeclTokens::namespaceOrAlias(const Decl *D) {
  if (const auto *NS = dyn_cast<NamespaceDecl>(D)) {
    if (NS->isInline())
      key(tok::kw_inline);
    key(tok::kw_namespace);
    attributes(NS);
    ident(NS->getIdentifier());
  } else if (const auto *NA = dyn_cast<NamespaceAliasDecl>(D)) {
    key(tok::kw_namespace);
    ident(NA->getIdentifier());
  } else {
    return DeclOfResult::NotDeclaration;
  }
  return done();
}

/// A template: its head, then the declaration it makes.
DeclOfResult DeclTokens::templateOf(const TemplateDecl *TD) {
  if (!TD || isa<TemplateTemplateParmDecl, BuiltinTemplateDecl>(TD))
    return DeclOfResult::NotDeclaration;
  std::string Head;
  llvm::raw_string_ostream OS(Head);
  TD->getTemplateParameters()->print(OS, C, Policy);
  text(Head);
  const NamedDecl *Templated = TD->getTemplatedDecl();
  if (isa<ConceptDecl>(TD)) {
    key(tok::kw_concept);
    ident(TD->getIdentifier());
  } else if (const auto *RD = dyn_cast<CXXRecordDecl>(Templated)) {
    record(RD, nullptr);
  } else if (const auto *FD = dyn_cast<FunctionDecl>(Templated)) {
    function(FD, false);
  } else if (const auto *VD = dyn_cast<VarDecl>(Templated)) {
    variable(VD, nullptr);
  } else if (isa<TypeAliasDecl>(Templated)) {
    key(tok::kw_using);
    ident(Templated->getIdentifier());
  } else {
    return DeclOfResult::NotDeclaration;
  }
  return done();
}

/// A variable (not a parameter), a field or a function the reflection \p V
/// reflects.
DeclOfResult DeclTokens::declaration(const APValue &V, const ValueDecl *D) {
  if (const auto *VD = dyn_cast<VarDecl>(D); VD && !isa<ParmVarDecl>(VD))
    variable(VD, isa<VarTemplateSpecializationDecl>(VD) ? &V : nullptr);
  else if (const auto *FD = dyn_cast<FieldDecl>(D))
    field(FD);
  else if (const auto *FD = dyn_cast<FunctionDecl>(D))
    function(FD,
             FD->isOutOfLine() && FD->getFriendObjectKind() == Decl::FOK_None);
  else
    return DeclOfResult::NotDeclaration;
  return done();
}

DeclOfResult clang::declOfTokens(
    ASTContext &C, const APValue &V, SmallVectorImpl<Token> &Toks,
    llvm::function_ref<bool(StringRef, SmallVectorImpl<Token> &)> Lex,
    llvm::function_ref<const TokenSequence *(const ParmVarDecl *)> Unparsed) {
  if (!V.isReflection())
    return DeclOfResult::NotDeclaration;
  ReflectionValue RV = V.getReflection();
  DeclTokens W(C, Toks, Lex, Unparsed);
  if (RV.isType())
    return W.type(V, RV.castAsType());
  if (RV.isNamespace())
    return W.namespaceOrAlias(RV.castAsNamespace());
  if (RV.isTemplate())
    return W.templateOf(RV.castAsTemplate().getAsTemplateDecl());
  if (RV.isDeclaration())
    return W.declaration(V, RV.castAsDeclaration());
  return DeclOfResult::NotDeclaration;
}

/// std::meta::decl_of.
static bool evaluateDeclOf(MetaContext &Ctx, const MetaArg &Arg,
                           APValue &Result) {
  SmallVector<Token, 16> Toks;
  TokenInjectionSema *TIS = getEffectsHost(Ctx);
  switch (declOfTokens(
      Ctx.getASTContext(), Arg.getValue(), Toks,
      [&](StringRef Text, SmallVectorImpl<Token> &Out) {
        return meta::lexTextAtCall(Ctx, Text, "<decl_of>", Out);
      },
      [&](const ParmVarDecl *P) {
        return TIS ? TIS->unparsedDefaultArgument(P) : nullptr;
      })) {
  case DeclOfResult::NotDeclaration:
    Ctx.failHard(diag::note_ti_decl_of_kind);
    return false;
  case DeclOfResult::NotLexed:
    return false;
  case DeclOfResult::Ok:
    break;
  }
  Result = reflect(makeSequenceAtCall(Ctx, Toks));
  return true;
}

/// 3 (s, pos, n): the subsequence; a token among them keeps whether it is
/// joint.
static bool evaluateSubsequence(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                                APValue &Result) {
  const TokenSequence *S;
  if (!getSequence(Ctx, Args[1], S))
    return false;
  uint64_t Pos = Args[2].getInt().getZExtValue();
  uint64_t N = Args[3].getInt().getZExtValue();
  if (Pos > S->size())
    return failBadOperation(Ctx, 3);
  N = std::min<uint64_t>(N, S->size() - Pos);
  Result = reflect(makeSequence(Ctx.getASTContext(), S->tokens().slice(Pos, N),
                                /*MarkJoints=*/false));
  return true;
}

/// 5 (r): the entity token of the reflection r.
static bool evaluateEntityToken(MetaContext &Ctx, const MetaArg &Arg,
                                APValue &Result) {
  ASTContext &C = Ctx.getASTContext();
  if (!Arg.getValue().isReflection()) {
    Ctx.failHard(diag::note_ti_cannot_become_token) << Arg.getType();
    return false;
  }
  Token Tok = TokenSequence::makeBoundToken(C, C.MetaInfoTy, Arg.getValue(),
                                            SourceLocation());
  Result = reflect(makeSequence(C, Tok));
  return true;
}

/// 6 (v): the tokens of the std::meta::operators value v.
static bool evaluateOperatorTokens(MetaContext &Ctx, const MetaArg &Arg,
                                   APValue &Result) {
  uint64_t V = Arg.getInt().getZExtValue();
  if (V == 0 || V > std::size(OperatorTable)) {
    Ctx.failHard(diag::note_ti_cannot_become_token)
        << ("the std::meta::operators value " + Twine(V)).str();
    return false;
  }
  const OperatorTokens &OT = OperatorTable[V - 1];
  SmallVector<Token, 3> Toks;
  for (unsigned I = 0; I != OT.NumKinds; ++I)
    Toks.push_back(makeToken(Ctx.getASTContext(), OT.Kinds[I]));
  Result = reflect(makeSequenceAtCall(Ctx, Toks));
  return true;
}

/// 7 (v): the token of the std::meta::punctuator value v.
static bool evaluatePunctuatorToken(MetaContext &Ctx, const MetaArg &Arg,
                                    APValue &Result) {
  uint64_t V = Arg.getInt().getZExtValue();
  if (V >= std::size(PunctuatorKinds)) {
    Ctx.failHard(diag::note_ti_cannot_become_token)
        << ("the std::meta::punctuator value " + Twine(V)).str();
    return false;
  }
  Result = reflect(makeSequenceAtCall(
      Ctx, makeToken(Ctx.getASTContext(), PunctuatorKinds[V])));
  return true;
}

/// 9 (pieces...): str_lit.
static bool evaluateStringLiteral(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                                  APValue &Result) {
  std::string Str;
  bool FirstIsString;
  tok::TokenKind Kind = tok::string_literal;
  if (!concatPieces(Ctx, Args, 1, Str, FirstIsString, &Kind))
    return false;
  StringRef Prefix = Kind == tok::wide_string_literal    ? "L"
                     : Kind == tok::utf16_string_literal ? "u"
                     : Kind == tok::utf32_string_literal ? "U"
                                                         : "";
  Result = reflect(makeSequenceAtCall(
      Ctx, makeLiteralToken(Ctx.getASTContext(), Kind,
                            (Prefix + quoteString(Str)).str())));
  return true;
}

/// 11 (t) and 12 (t): what the entity token t stands for, and the
/// reflection of the value of the value token t.
static bool evaluateBoundValue(MetaContext &Ctx, int64_t Op, const MetaArg &Arg,
                               APValue &Result) {
  const Token *Tok;
  if (!getOneToken(Ctx, Arg, Tok))
    return false;
  bool WantEntity = Op == 11;
  const ConstantExpr *CE = TokenSequence::getBoundValue(*Tok);
  if (!CE || CE->getType()->isMetaInfoType() != WantEntity) {
    Ctx.failHard(diag::note_ti_not_entity_token) << int(!WantEntity);
    return false;
  }
  if (WantEntity)
    Result = CE->getAPValueResult();
  else
    Result = APValue(ReflectionValue::makeValue(
        Ctx.getASTContext(), CE->getType().getUnqualifiedType(),
        CE->getAPValueResult()));
  return true;
}

/// 13 (t): literal_of.
static bool evaluateLiteralOf(MetaContext &Ctx, const MetaArg &Arg,
                              APValue &Result) {
  const Token *Tok;
  if (!getOneToken(Ctx, Arg, Tok))
    return false;
  return literalTokenValue(Ctx, *Tok, Result);
}

/// 2 (a, b): a followed by b.
static bool evaluateConcat(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                           APValue &Result) {
  const TokenSequence *A, *B;
  if (!getSequence(Ctx, Args[1], A) || !getSequence(Ctx, Args[2], B))
    return false;
  Result = reflect(TokenSequence::concat(Ctx.getASTContext(), A, B));
  return true;
}

static bool evaluateTokenSeq(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                             APValue &Result) {
  int64_t Op = Args[0].getInt().getSExtValue();
  switch (Op) {
  case 0:
    return evaluateSubstitute(Ctx, Args, Result);
  case 1:
    Result = reflect(TokenSequence::createEmpty(Ctx.getASTContext()));
    return true;
  case 2:
    return evaluateConcat(Ctx, Args, Result);
  case 3:
    return evaluateSubsequence(Ctx, Args, Result);
  case 4:
    return evaluateValueToken(Ctx, Args[1], Result);
  case 5:
    return evaluateEntityToken(Ctx, Args[1], Result);
  case 6:
    return evaluateOperatorTokens(Ctx, Args[1], Result);
  case 7:
    return evaluatePunctuatorToken(Ctx, Args[1], Result);
  case 8:
    return evaluateIdentifier(Ctx, Args, Result);
  case 9:
    return evaluateStringLiteral(Ctx, Args, Result);
  case 10:
    return evaluateTokenize(Ctx, Args, Result);
  case 11:
  case 12:
    return evaluateBoundValue(Ctx, Op, Args[1], Result);
  case 13:
    return evaluateLiteralOf(Ctx, Args[1], Result);
  case 14:
    return evaluateDiagAt(Ctx, Args, Result);
  case 15:
  case 16:
  case 17:
  case 18:
  case 19:
    return evaluateInput(Ctx, Op, Args, Result);
  case 20:
    return evaluateDeclOf(Ctx, Args[1], Result);
  case 21:
    return evaluateTokenizeAt(Ctx, Args, Result);
  default:
    return failBadOperation(Ctx, Op);
  }
}

//===----------------------------------------------------------------------===//
// Values of literal tokens (literal_of, gtl::literal_value)
//===----------------------------------------------------------------------===//

/// The code units of the string literal spelled \p Spelling, of kind \p Kind
/// (a string literal token kind), in \p Out, and their width in bytes in
/// \p Width; false if it does not parse.
static bool parseStringLiteral(const ASTContext &C, tok::TokenKind Kind,
                               StringRef Spelling, std::string &Out,
                               unsigned &Width) {
  Token T;
  T.startToken();
  T.setKind(Kind);
  T.setLiteralData(Spelling.data());
  T.setLength(Spelling.size());
  StringLiteralParser P(T, C.getSourceManager(), C.getLangOpts(),
                        C.getTargetInfo());
  if (P.hadError)
    return false;
  Out = P.GetString().str();
  switch (Kind) {
  case tok::wide_string_literal:
    Width = C.getTargetInfo().getWCharWidth() / 8;
    break;
  case tok::utf16_string_literal:
    Width = 2;
    break;
  case tok::utf32_string_literal:
    Width = 4;
    break;
  default:
    Width = 1;
    break;
  }
  return true;
}

/// The value of an ordinary or UTF-8 string literal token (unescaped);
/// nothing for any other token.
static std::optional<std::string> stringLiteralValue(const ASTContext &C,
                                                     const Token &T) {
  if (TokenSequence::getBoundValue(T) || T.isAnnotation() ||
      !T.isOneOf(tok::string_literal, tok::utf8_string_literal))
    return std::nullopt;
  std::string Out;
  unsigned Width;
  if (!parseStringLiteral(C, T.getKind(), TokenSequence::spelling(T), Out,
                          Width) ||
      Width != 1)
    return std::nullopt;
  return Out;
}

/// For a character literal token kind \p K: the kind of string literal of
/// the same encoding and the literal's type; false for another kind.
static bool charLiteralKinds(const ASTContext &C, tok::TokenKind K,
                             tok::TokenKind &StrKind, QualType &Ty) {
  switch (K) {
  case tok::char_constant:
    StrKind = tok::string_literal;
    Ty = C.CharTy;
    return true;
  case tok::wide_char_constant:
    StrKind = tok::wide_string_literal;
    Ty = C.WCharTy;
    return true;
  case tok::utf8_char_constant:
    StrKind = tok::utf8_string_literal;
    Ty = C.getLangOpts().Char8 ? C.Char8Ty : C.CharTy;
    return true;
  case tok::utf16_char_constant:
    StrKind = tok::utf16_string_literal;
    Ty = C.Char16Ty;
    return true;
  case tok::utf32_char_constant:
    StrKind = tok::utf32_string_literal;
    Ty = C.Char32Ty;
    return true;
  default:
    return false;
  }
}

/// The character literal spelled \p S as a string literal of the same
/// encoding: its body between the quotes, with a '"' escaped; empty if
/// \p S is not quoted.
static std::string charLiteralAsString(StringRef S) {
  size_t Open = S.find('\'');
  if (Open == StringRef::npos || S.size() < Open + 2 || S.back() != '\'')
    return "";
  std::string Str = (S.substr(0, Open) + "\"").str();
  StringRef Body = S.substr(Open + 1, S.size() - Open - 2);
  for (size_t I = 0; I < Body.size(); ++I) {
    if (Body[I] == '\\' && I + 1 < Body.size()) {
      Str += Body[I];
      Str += Body[++I];
    } else if (Body[I] == '"') {
      Str += "\\\"";
    } else {
      Str += Body[I];
    }
  }
  Str += '"';
  return Str;
}

/// Code unit \p I of \p Units, code units of \p Width bytes.
static uint32_t codeUnit(StringRef Units, unsigned Width, size_t I) {
  if (Width == 1)
    return static_cast<unsigned char>(Units[I]);
  if (Width == 2) {
    uint16_t H;
    std::memcpy(&H, Units.data() + 2 * I, 2);
    return H;
  }
  uint32_t U;
  std::memcpy(&U, Units.data() + 4 * I, 4);
  return U;
}

/// The value and type of a character literal token: its text as a string
/// literal of the same encoding, one code unit (an ordinary literal of
/// several characters: an int, as Clang evaluates it).
static bool charLiteralValue(const ASTContext &C, const Token &T, QualType &Ty,
                             APValue &V) {
  tok::TokenKind StrKind;
  if (!charLiteralKinds(C, T.getKind(), StrKind, Ty))
    return false;
  std::string Str = charLiteralAsString(TokenSequence::spelling(T));
  std::string Units;
  unsigned Width;
  if (Str.empty() || !parseStringLiteral(C, StrKind, Str, Units, Width) ||
      Units.empty())
    return false;
  size_t N = Units.size() / Width;
  uint64_t Value;
  if (N == 1) {
    Value = codeUnit(Units, Width, 0);
  } else if (T.is(tok::char_constant)) {
    Ty = C.IntTy;
    Value = 0;
    for (size_t I = 0; I != N; ++I)
      Value = (Value << 8) | codeUnit(Units, Width, I);
  } else {
    return false;
  }
  unsigned Bits = C.getIntWidth(Ty);
  bool Unsigned =
      Ty->isUnsignedIntegerOrEnumerationType() || !Ty->isSignedIntegerType();
  V = APValue(llvm::APSInt(llvm::APInt(Bits, Value, /*isSigned=*/false,
                                       /*implicitTrunc=*/true),
                           Unsigned));
  return true;
}

/// The character type of a string literal of kind \p K.
static QualType stringCharType(const ASTContext &C, tok::TokenKind K) {
  switch (K) {
  case tok::wide_string_literal:
    return C.WideCharTy;
  case tok::utf8_string_literal:
    return C.getLangOpts().Char8 ? C.Char8Ty : C.CharTy;
  case tok::utf16_string_literal:
    return C.Char16Ty;
  case tok::utf32_string_literal:
    return C.Char32Ty;
  default:
    return C.CharTy;
  }
}

/// What reflect_constant_string gives for a string literal of kind \p K
/// whose code units of \p Width bytes are \p Units: the array of them and a
/// terminating null, of its character type.
static bool reflectStringUnits(MetaContext &Ctx, tok::TokenKind K,
                               StringRef Units, unsigned Width,
                               APValue &Result) {
  ASTContext &C = Ctx.getASTContext();
  QualType CharTy = stringCharType(C, K);
  unsigned Bits = C.getTypeSize(CharTy);
  bool Unsigned = !CharTy->isSignedIntegerType();
  SmallVector<ReflectionValue, 32> Elems;
  for (size_t I = 0, N = Units.size() / Width; I <= N; ++I) {
    uint64_t U = 0;
    if (I != N)
      std::memcpy(&U, Units.data() + I * Width, Width);
    Elems.push_back(ReflectionValue::makeValue(
        C, CharTy,
        APValue(llvm::APSInt(llvm::APInt(Bits, U, /*isSigned=*/false,
                                         /*implicitTrunc=*/true),
                             Unsigned))));
  }
  ReflectionValue R;
  if (!meta::reflectConstantArray(Ctx, CharTy, Elems, R))
    return false;
  Result = APValue(R);
  return true;
}

/// The value and type of an integer, floating or character literal token,
/// or of true or false; false for another token.
static bool scalarLiteralValue(const ASTContext &C, const Token &T,
                               QualType &Ty, APValue &V) {
  if (T.is(tok::numeric_constant))
    return TokenSequence::getNumericLiteralValue(C, TokenSequence::spelling(T),
                                                 Ty, V);
  if (T.isOneOf(tok::kw_true, tok::kw_false)) {
    Ty = C.BoolTy;
    V = APValue(llvm::APSInt(llvm::APInt(1, T.is(tok::kw_true)),
                             /*isUnsigned=*/true));
    return true;
  }
  return charLiteralValue(C, T, Ty, V);
}

/// literal_of: the value of the literal token \p T (an integer, floating or
/// character literal, true or false; a value token; or an interpolated value
/// reflection), as reflect_constant gives it; for a string literal, what
/// reflect_constant_string gives. Fails (an exception) for another token.
static bool literalTokenValue(MetaContext &Ctx, const Token &T,
                              APValue &Result) {
  ASTContext &C = Ctx.getASTContext();
  if (const ConstantExpr *CE = TokenSequence::getBoundValue(T)) {
    if (!CE->getType()->isMetaInfoType()) {
      Result = APValue(ReflectionValue::makeValue(
          C, CE->getType().getUnqualifiedType(), CE->getAPValueResult()));
      return true;
    }
    // An interpolated value reflection (reflect_constant(v)) is its value.
    const APValue &RV = CE->getAPValueResult();
    if (RV.isReflection() && RV.getReflection().isValue()) {
      Result = RV;
      return true;
    }
  } else if (!T.isAnnotation() && tok::isStringLiteral(T.getKind())) {
    std::string Units;
    unsigned Width;
    if (parseStringLiteral(C, T.getKind(), TokenSequence::spelling(T), Units,
                           Width))
      return reflectStringUnits(Ctx, T.getKind(), Units, Width, Result);
  } else if (!T.isAnnotation()) {
    QualType Ty;
    APValue V;
    if (scalarLiteralValue(C, T, Ty, V)) {
      Result = APValue(ReflectionValue::makeValue(C, Ty, V));
      return true;
    }
  }
  Ctx.fail(diag::note_ti_not_literal_token);
  return false;
}

//===----------------------------------------------------------------------===//
// __builtin_ti_token_query
//===----------------------------------------------------------------------===//

/// 6: current_access, the access of the block's position; -1 outside a
/// class.
static bool evaluateCurrentAccess(MetaContext &Ctx, APValue &Result) {
  SemaProxy *SP = Ctx.getSemaProxy();
  const ConstevalBlockDecl *B = SP ? SP->getInjectionSource().Block : nullptr;
  if (!B || !isa<CXXRecordDecl>(B->getDeclContext())) {
    Result = Ctx.makeInt(llvm::APSInt::get(-1));
    return true;
  }
  AccessSpecifier AS = B->getAccess();
  Result = Ctx.makeInt(AS == AS_none ? 0 : static_cast<unsigned>(AS));
  return true;
}

/// 10 (begin), 11 (s: one item) and 12 (end): try_queue_injection, where
/// queue_injection may be called. In a decorator or a hook it is an error,
/// reported once at the start, and no item is queued.
static bool evaluateTryQueue(MetaContext &Ctx, int64_t Op,
                             ArrayRef<MetaArg> Args, APValue &Result) {
  const TokenSequence *Seq = nullptr;
  if (Op == 11 && !getSequence(Ctx, Args[1], Seq))
    return false;
  TokenInjectionSema *TIS = getEffectsHost(Ctx);
  if (!TIS)
    return false;
  InjectionSource Source = getInjectionSource(Ctx, "try_queue_injection");
  if (!Source)
    return false;
  SourceRange Site = Ctx.getMetafunctionCallRange();
  if (!Source.Block) {
    if (Op == 10)
      Ctx.getASTContext().getDiagnostics().Report(
          Site.getBegin(), diag::err_ti_wellformed_in_decorator)
          << "try_queue_injection";
    Result = Ctx.makeInt(llvm::APSInt::get(Op == 11 ? 0 : 1));
    return true;
  }
  if (Op == 10) {
    if (!TIS->beginTryQueue(Source, Site))
      return Ctx.failUnsupported();
    Result = Ctx.makeInt(llvm::APSInt::get(1));
    return true;
  }
  if (Op == 12) {
    TIS->endTryQueue();
    Result = Ctx.makeInt(llvm::APSInt::get(1));
    return true;
  }
  std::optional<bool> OK = TIS->tryQueueItem(Source, Seq, Site);
  if (!OK)
    return Ctx.failUnsupported();
  if (*OK)
    if (TokenInjectionDump *Dump = TIS->getInjectionDump())
      Dump->record(
          Dump->levelOf(Site.getBegin()), "try_queue_injection",
          TokenInjectionDump::metafunctionName(Ctx.getCallingFunction()),
          TokenInjectionDump::entityName(nullptr), Site.getBegin(),
          /*Extra=*/"", Seq);
  Result = Ctx.makeInt(llvm::APSInt::get(*OK ? 1 : 0));
  return true;
}

/// 9 (s): is_well_formed, where queue_injection may be called; an error in
/// a decorator or a hook.
static bool evaluateIsWellFormed(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                                 APValue &Result) {
  const TokenSequence *Seq;
  if (!getSequence(Ctx, Args[1], Seq))
    return false;
  TokenInjectionSema *TIS = getEffectsHost(Ctx);
  if (!TIS)
    return false;
  InjectionSource Source = getInjectionSource(Ctx, "is_well_formed");
  if (!Source)
    return false;
  if (!Source.Block) {
    Ctx.getASTContext().getDiagnostics().Report(
        Ctx.getMetafunctionCallRange().getBegin(),
        diag::err_ti_wellformed_in_decorator)
        << "is_well_formed";
    Result = Ctx.makeInt(llvm::APSInt::get(0));
    return true;
  }
  std::optional<bool> OK =
      TIS->isWellFormed(Source, Seq, Ctx.getMetafunctionCallRange());
  if (!OK)
    return Ctx.failUnsupported();
  Result = Ctx.makeInt(llvm::APSInt::get(*OK ? 1 : 0));
  return true;
}

/// 1-5, 7, 8 (t): a property of the one token t.
static bool evaluateOneTokenQuery(MetaContext &Ctx, int64_t Op,
                                  const MetaArg &Arg, APValue &Result) {
  const Token *Tok;
  if (!getOneToken(Ctx, Arg, Tok))
    return false;
  switch (Op) {
  case 1:
    Result = Ctx.makeInt(static_cast<unsigned>(TokenSequence::classify(*Tok)));
    return true;
  case 2:
    Result =
        Ctx.makeInt(Tok->isAnnotation() ? 0 : operatorOfKind(Tok->getKind()));
    return true;
  case 3: {
    int P = Tok->isAnnotation() ? -1 : punctuatorOfKind(Tok->getKind());
    Result = Ctx.makeInt(llvm::APSInt::get(P));
    return true;
  }
  case 4:
    Result = Ctx.makeBool(TokenSequence::isEntityToken(*Tok));
    return true;
  case 8:
    Result = Ctx.makeBool(Tok->isJointWithNext());
    return true;
  case 7: {
    // The length of the value of an ordinary or UTF-8 string literal; -1
    // for another token.
    std::optional<std::string> S =
        stringLiteralValue(Ctx.getASTContext(), *Tok);
    Result = Ctx.makeInt(
        llvm::APSInt::get(S ? static_cast<int64_t>(S->size()) : -1));
    return true;
  }
  default:
    Result = Ctx.makeBool(TokenSequence::isValueToken(*Tok));
    return true;
  }
}

static bool evaluateTokenQuery(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                               APValue &Result) {
  int64_t Op = Args[0].getInt().getSExtValue();
  if (Op == 0) {
    const TokenSequence *S;
    if (!getSequence(Ctx, Args[1], S))
      return false;
    Result = Ctx.makeInt(S->size());
    return true;
  }
  if (Op == 6)
    return evaluateCurrentAccess(Ctx, Result);
  if (Op == 9)
    return evaluateIsWellFormed(Ctx, Args, Result);
  if (Op == 10 || Op == 11 || Op == 12)
    return evaluateTryQueue(Ctx, Op, Args, Result);
  if (Op < 0 || Op > 8)
    return failBadOperation(Ctx, Op);
  return evaluateOneTokenQuery(Ctx, Op, Args[1], Result);
}

//===----------------------------------------------------------------------===//
// __builtin_ti_token_text
//===----------------------------------------------------------------------===//

/// pretty_string_of: the text of the dumps (lines, indentation, entity and
/// value tokens marked), without a final line break.
static std::string prettyString(const ASTContext &C, const TokenSequence &S) {
  std::string Out;
  llvm::raw_string_ostream OS(Out);
  S.print(OS, C, TokenSequence::PrintLines | TokenSequence::PrintMarks);
  while (!Out.empty() && Out.back() == '\n')
    Out.pop_back();
  return Out;
}

/// A null pointer to char: the text a query gives when there is none.
static APValue nullText() {
  return APValue(static_cast<const ValueDecl *>(nullptr), CharUnits::Zero(),
                 APValue::NoLValuePath(), /*IsNullPtr=*/true);
}

/// gtl::spelling_of: the spelling of one token as written; a token with no
/// spelling of its own (an entity or value token) as display_string_of
/// prints it.
static std::string spellingOf(const ASTContext &C, const Token &Tok) {
  if (!TokenSequence::getBoundValue(Tok) && !Tok.isAnnotation())
    if (StringRef S = TokenSequence::spelling(Tok); !S.empty())
      return S.str();
  std::string Text;
  llvm::raw_string_ostream OS(Text);
  TokenSequence::create(C, ArrayRef<Token>(Tok))->print(OS, C);
  return Text;
}

/// 4 (s): source_text_of; none if the sequence is not one piece of source
/// text (<meta> throws).
static std::optional<std::string> sourceTextOf(MetaContext &Ctx,
                                               const TokenSequence &S) {
  MetaSema *MS = Ctx.getMetaSema();
  return getSourceText(Ctx.getASTContext(), S.tokens(),
                       MS ? MS->getTranslationUnitTokens() : nullptr);
}

/// The text operation \p Op of \p Args gives in \p Text; none (a null
/// pointer) where there is no text; false after a note.
static bool tokenText(MetaContext &Ctx, int64_t Op, ArrayRef<MetaArg> Args,
                      std::optional<std::string> &Text) {
  ASTContext &C = Ctx.getASTContext();
  const TokenSequence *S;
  const Token *Tok;
  switch (Op) {
  case 0:
  case 1:
  case 4:
    if (!getSequence(Ctx, Args[1], S))
      return false;
    if (Op == 4) {
      Text = sourceTextOf(Ctx, *S);
    } else if (Op == 1) {
      Text = prettyString(C, *S);
    } else {
      Text.emplace();
      llvm::raw_string_ostream OS(*Text);
      S->print(OS, C);
    }
    return true;
  case 2:
    if (!getOneToken(Ctx, Args[1], Tok))
      return false;
    if (TokenSequence::classify(*Tok) != TokenClass::Identifier)
      return failBadOperation(Ctx, Op);
    Text = TokenSequence::spelling(*Tok).str();
    return true;
  case 3: {
    uint64_t V = Args[1].getInt().getZExtValue();
    if (V >= std::size(PunctuatorKinds))
      return failBadOperation(Ctx, Op);
    Text = tok::getPunctuatorSpelling(PunctuatorKinds[V]);
    return true;
  }
  case 5:
    if (!getOneToken(Ctx, Args[1], Tok))
      return false;
    Text = spellingOf(C, *Tok);
    return true;
  case 6:
    // The value of an ordinary or UTF-8 string literal token (the length:
    // query 7).
    if (!getOneToken(Ctx, Args[1], Tok))
      return false;
    Text = stringLiteralValue(C, *Tok);
    return true;
  default:
    return failBadOperation(Ctx, Op);
  }
}

static bool evaluateTokenText(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                              APValue &Result) {
  std::optional<std::string> Text;
  if (!tokenText(Ctx, Args[0].getInt().getSExtValue(), Args, Text))
    return false;
  Result = Text ? Ctx.makeStaticString(*Text, Ctx.getASTContext().CharTy)
                : nullText();
  return true;
}

//===----------------------------------------------------------------------===//
// __builtin_ti_inject
//===----------------------------------------------------------------------===//

/// The target of queue_injection(t, s): a namespace (an alias stands for its
/// namespace) or a class. Null after a note.
static Decl *getInjectionTarget(MetaContext &Ctx, const MetaArg &Arg) {
  const APValue &V = Arg.getValue();
  if (V.isReflection()) {
    ReflectionValue R = V.getReflection();
    if (R.isNamespace()) {
      const Decl *D = R.castAsNamespace();
      if (const auto *Alias = dyn_cast<NamespaceAliasDecl>(D))
        D = Alias->getNamespace();
      return const_cast<Decl *>(D);
    }
    if (R.isType())
      if (CXXRecordDecl *RD = R.castAsType()->getAsCXXRecordDecl())
        return RD;
  }
  Ctx.failHard(diag::note_ti_inject_bad_target);
  return nullptr;
}

/// The namespace whose scope the statements that std::meta::at_runtime
/// queues from \p Source are parsed in: the namespace enclosing the consteval
/// block, or the declaration being decorated (for a member: its outermost
/// class).
const DeclContext *InjectionSource::getPlace() const {
  if (TokenDecoratorPlace)
    return TokenDecoratorPlace;
  const Decl *D = Block ? cast<Decl>(Block) : Decorated;
  return D->getDeclContext();
}

static Decl *getAtRuntimeNamespace(InjectionSource Source) {
  return cast<Decl>(const_cast<DeclContext *>(
      Source.getPlace()->getEnclosingNamespaceContext()));
}

/// 4 (r, f): queue_meta_function: f(r) is applied when
/// the consteval block (or decorator run) ends.
static bool evaluateQueueMetaFunction(MetaContext &Ctx,
                                      ArrayRef<MetaArg> Args) {
  ReflectionValue R = Args[1].getReflection(), F = Args[2].getReflection();
  // A namespace too: it can be decorated.
  const Decl *Entity = R.getDecl();
  if (!Entity)
    return failExpectedReflection(Ctx, "an entity that can be decorated", R);
  const FunctionDecl *Fn = nullptr;
  if (F.isDeclaration())
    Fn = dyn_cast<FunctionDecl>(F.castAsDeclaration());
  if (!Fn)
    return failExpectedReflection(Ctx, "a function", F);
  TokenInjectionSema *TIS = getEffectsHost(Ctx);
  if (!TIS)
    return false;
  InjectionSource Source = getInjectionSource(Ctx, "queue_meta_function");
  if (!Source)
    return false;
  TIS->queueMetaFunction(Source, const_cast<Decl *>(Entity), Fn,
                         Ctx.getMetafunctionCallRange());
  return true;
}

/// 0 (s) and 1 (t, s): queue_injection, an effect of the evaluation of a
/// consteval block. 3 (s, d): at_runtime. There is no operation 2.
static bool evaluateInject(MetaContext &Ctx, ArrayRef<MetaArg> Args) {
  int64_t Op = Args[0].getInt().getSExtValue();
  if (Op == 4)
    return evaluateQueueMetaFunction(Ctx, Args);
  if (Op == 5)
    return evaluateQueueResumeAt(Ctx, Args);
  if (Op < 0 || Op > 3 || Op == 2)
    return failBadOperation(Ctx, Op);
  const TokenSequence *Seq;
  if (!getSequence(Ctx, Args[Op == 1 ? 2 : 1], Seq))
    return false;
  Decl *Target = nullptr;
  if (Op == 1 && !(Target = getInjectionTarget(Ctx, Args[1])))
    return false;
  TokenInjectionSema *TIS = getEffectsHost(Ctx);
  if (!TIS)
    return false;
  StringRef Name = Op == 3 ? "at_runtime" : "queue_injection";
  // From a consteval block or a decorator.
  InjectionSource Source = getInjectionSource(Ctx, Name);
  if (!Source)
    return false;
  SourceRange Site = Ctx.getMetafunctionCallRange();
  if (Op == 3)
    Target = getAtRuntimeNamespace(Source);
  // The expansion log: at the call, with the function that made it.
  if (TokenInjectionDump *Dump = TIS->getInjectionDump())
    Dump->record(Dump->levelOf(Site.getBegin()), Name,
                 TokenInjectionDump::metafunctionName(Ctx.getCallingFunction()),
                 TokenInjectionDump::entityName(Target), Site.getBegin(),
                 /*Extra=*/"", Seq);
  // The final class definitions: who queued what, by the call.
  if (TokenInjectionDump *CF = TIS->getClassFinalDump(); CF && Op != 3)
    CF->noteInjectionBy(
        Site.getBegin(),
        TokenInjectionDump::metafunctionName(Ctx.getCallingFunction()),
        Source.Decorated);
  if (Op == 3) {
    TIS->queueAtRuntime(Source, Target, Seq, Site,
                        /*AllowDuplicates=*/!Args[2].getInt().isZero());
    return true;
  }
  TIS->queueInjection(Source, Target, Seq, Site);
  return true;
}

/// The declaration that annotate adds to for the entity \p R represents: a
/// class or an enumeration (also named through an alias), a variable, a
/// function, an enumerator, a non-static data member, a namespace other than
/// the global one; null for anything else.
static Decl *getAnnotatableEntity(ReflectionValue R) {
  switch (R.getKind()) {
  case ReflectionKind::Type:
    return R.castAsType().getCanonicalType()->getAsTagDecl();
  case ReflectionKind::Declaration: {
    const ValueDecl *D = R.castAsDeclaration();
    if (isa<VarDecl, FunctionDecl, EnumConstantDecl, FieldDecl>(D) &&
        !isa<ParmVarDecl>(D))
      return const_cast<ValueDecl *>(D);
    return nullptr;
  }
  case ReflectionKind::Parameter:
    return const_cast<ParmVarDecl *>(R.castAsParameter());
  case ReflectionKind::Namespace: {
    const Decl *NS = R.castAsNamespace();
    if (const auto *Alias = dyn_cast<NamespaceAliasDecl>(NS))
      NS = Alias->getNamespace();
    return isa<TranslationUnitDecl>(NS) ? nullptr : const_cast<Decl *>(NS);
  }
  default:
    return nullptr;
  }
}

/// The class type that \p T (a type reflection's type) names, with its
/// typedefs and cv-qualifiers stripped; null for any other type. Unions
/// included.
static const CXXRecordDecl *getClassOfType(QualType T) {
  return T->getAsCXXRecordDecl();
}

/// define_base(t, {a, v}) (__builtin_ti_edit op 1): a value, allowed in any
/// constant evaluation (as data_member_spec).
static bool evaluateDefineBase(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                               APValue &Result) {
  const APValue &T = Args[1].getValue();
  if (!T.isReflection() || !T.getReflection().isType()) {
    Ctx.failHard(diag::note_ti_define_base_not_type);
    return false;
  }
  QualType Type = T.getReflection().castAsType();
  const CXXRecordDecl *RD = getClassOfType(Type);
  if (!RD || RD->isUnion()) {
    Ctx.failHard(diag::note_ti_base_not_class) << Type;
    return false;
  }
  int64_t A = Args[2].getInt().getSExtValue();
  if (A < 0 || A > 2) {
    Ctx.failHard(diag::note_ti_define_base_bad_access);
    return false;
  }
  AccessSpecifier Access = A == 0   ? AS_public
                           : A == 1 ? AS_protected
                                    : AS_private;
  Result = APValue(
      ReflectionValue::makeBaseDescription(ReflectedBaseDescription::get(
          Ctx.getASTContext(), Type, Access, Args[3].getInt().getBoolValue())));
  return true;
}

/// The class add_base adds to: one being defined, not a union. Null after a
/// note.
static const CXXRecordDecl *getOpenClass(MetaContext &Ctx, const APValue &Cls) {
  const CXXRecordDecl *Class =
      Cls.isReflection() && Cls.getReflection().isType()
          ? getClassOfType(Cls.getReflection().castAsType())
          : nullptr;
  if (!Class) {
    Ctx.failHard(diag::note_ti_add_base_not_class);
    return nullptr;
  }
  QualType ClassTy = Ctx.getASTContext().getCanonicalTagType(Class);
  if (Class->isCompleteDefinition()) {
    Ctx.failHard(diag::note_ti_add_base_not_open) << ClassTy << 0;
    Ctx.note(Class->getDefinition()->getLocation(),
             diag::note_ti_complete_class_since)
        << ClassTy
        << (Class->getTemplateSpecializationKind() ==
            TSK_ImplicitInstantiation);
    return nullptr;
  }
  if (!Class->isBeingDefined()) {
    Ctx.failHard(diag::note_ti_add_base_not_open) << ClassTy << 1;
    return nullptr;
  }
  if (Class->isUnion()) {
    Ctx.failHard(diag::note_ti_add_base_union) << ClassTy;
    return nullptr;
  }
  return Class;
}

/// The base add_base adds, \p B: a description, or a class type for a
/// public non-virtual base.
static bool getBaseToAdd(MetaContext &Ctx, const APValue &B, QualType &Base,
                         AccessSpecifier &Access, bool &Virtual) {
  Access = AS_public;
  Virtual = false;
  if (B.isReflection() && B.getReflection().isBaseDescription()) {
    const ReflectedBaseDescription *D =
        B.getReflection().castAsBaseDescription();
    Base = D->getType();
    Access = D->getAccess();
    Virtual = D->isVirtual();
  } else if (B.isReflection() && B.getReflection().isType()) {
    Base = B.getReflection().castAsType();
  } else {
    Ctx.failHard(diag::note_ti_add_base_bad_base);
    return false;
  }
  Base = Ctx.getASTContext().getCanonicalType(Base).getUnqualifiedType();
  return true;
}

/// Whether \p Base can be a base of \p Class: a complete class (a class
/// template specialization is instantiated) other than \p Class, not
/// anonymous, not final, not a base already.
static bool checkBase(MetaContext &Ctx, const CXXRecordDecl *Class,
                      QualType Base) {
  QualType ClassTy = Ctx.getASTContext().getCanonicalTagType(Class);
  const CXXRecordDecl *BaseRD = getClassOfType(Base);
  if (!BaseRD || BaseRD->isUnion()) {
    Ctx.failHard(diag::note_ti_base_not_class) << Base;
    return false;
  }
  if (BaseRD->getCanonicalDecl() == Class->getCanonicalDecl()) {
    Ctx.failHard(diag::note_ti_add_base_self) << ClassTy;
    return false;
  }
  MetaSema *MS = Ctx.requireMetaSema();
  if (!MS)
    return false;
  if (!MS->requireCompleteType(Ctx.getLoc(), Base)) {
    Ctx.failHard(diag::note_ti_add_base_incomplete) << Base;
    return false;
  }
  BaseRD = BaseRD->getDefinition();
  if (BaseRD->isAnonymousStructOrUnion()) {
    Ctx.failHard(diag::note_ti_add_base_anonymous) << Base;
    return false;
  }
  if (BaseRD->hasAttr<FinalAttr>()) {
    Ctx.failHard(diag::note_ti_add_base_final) << Base << ClassTy;
    return false;
  }
  for (const CXXBaseSpecifier &Old : Class->bases())
    if (Ctx.getASTContext().hasSameUnqualifiedType(Old.getType(), Base)) {
      Ctx.failHard(diag::note_ti_add_base_duplicate) << Base;
      return false;
    }
  return true;
}

/// The expansion log's line for an added base: what was added, below the
/// call.
static void recordAddedBase(MetaContext &Ctx, TokenInjectionDump &Dump,
                            const CXXRecordDecl *Class, QualType Base,
                            AccessSpecifier Access, bool Virtual,
                            const TokenSequence &Init) {
  ASTContext &C = Ctx.getASTContext();
  std::string Text;
  llvm::raw_string_ostream OS(Text);
  OS << (Access == AS_private     ? "private "
         : Access == AS_protected ? "protected "
                                  : "public ")
     << (Virtual ? "virtual " : "");
  PrintingPolicy Policy = C.getPrintingPolicy();
  Policy.SuppressTagKeyword = true;
  Base.print(OS, Policy);
  if (!Init.empty()) {
    OS << " initialized with ";
    Init.print(OS, C);
  }
  SourceLocation Loc = Ctx.getMetafunctionCallRange().getBegin();
  Dump.recordText(
      Dump.levelOf(Loc), "add_base",
      TokenInjectionDump::metafunctionName(Ctx.getCallingFunction()),
      TokenInjectionDump::entityName(Class), Loc, /*Extra=*/"", Text);
}

/// add_base(c, b, s) (__builtin_ti_edit op 2), with its checks; appending
/// the base is TokenInjectionSema::addBase.
static bool evaluateAddBase(MetaContext &Ctx, TokenInjectionSema &TIS,
                            ArrayRef<MetaArg> Args, APValue &Result) {
  const CXXRecordDecl *Class = getOpenClass(Ctx, Args[1].getValue());
  if (!Class)
    return false;
  QualType Base;
  AccessSpecifier Access;
  bool Virtual;
  if (!getBaseToAdd(Ctx, Args[2].getValue(), Base, Access, Virtual) ||
      !checkBase(Ctx, Class, Base))
    return false;
  const TokenSequence *Init;
  if (!getSequence(Ctx, Args[3], Init))
    return false;
  if (!Init->empty() &&
      !Init->tokens().front().isOneOf(tok::l_paren, tok::l_brace)) {
    Ctx.failHard(diag::note_ti_add_base_bad_init);
    return false;
  }
  unsigned Index;
  SmallVector<TokenInjectionSema::EvaluationCall, 8> Calls;
  Ctx.getEvaluationCalls(Calls);
  switch (TIS.addBase(const_cast<CXXRecordDecl *>(Class), Base, Access, Virtual,
                      Init, Ctx.getMetafunctionCallRange(), Calls, Index)) {
  case TokenInjectionSema::AddBaseResult::Added:
    break;
  case TokenInjectionSema::AddBaseResult::NotOpen:
    Ctx.failHard(diag::note_ti_add_base_not_open)
        << Ctx.getASTContext().getCanonicalTagType(Class) << 1;
    return false;
  case TokenInjectionSema::AddBaseResult::Failed:
    return false;
  }
  if (TokenInjectionDump *CF = TIS.getClassFinalDump())
    CF->noteBaseAdded(
        Class, Base,
        TokenInjectionDump::metafunctionName(Ctx.getCallingFunction()),
        Ctx.getMetafunctionCallRange().getBegin());
  if (TokenInjectionDump *Dump = TIS.getInjectionDump())
    recordAddedBase(Ctx, *Dump, Class, Base, Access, Virtual, *Init);
  Result = APValue(
      ReflectionValue::makeBaseSpecifier(Ctx.getASTContext(), Class, Index));
  return true;
}

/// remove(r) (__builtin_ti_edit op 3) of an annotation.
static bool evaluateRemove(MetaContext &Ctx, TokenInjectionSema &TIS,
                           ArrayRef<MetaArg> Args, APValue &Result) {
  const APValue &R = Args[1].getValue();
  if (!R.isReflection() || !R.getReflection().isAnnotation()) {
    Ctx.failHard(diag::note_ti_remove_bad_reflection);
    return false;
  }
  const Decl *Owner = R.getReflection().getAnnotationOperand()->getOwner();
  if (!TIS.removeAnnotation(
          Owner, const_cast<CXX26AnnotationAttr *>(cast<CXX26AnnotationAttr>(
                     R.getReflection().castAsAnnotation())))) {
    Ctx.failHard(diag::note_ti_remove_not_decorator) << cast<NamedDecl>(Owner);
    return false;
  }
  if (TokenInjectionDump *CF = TIS.getClassFinalDump())
    CF->noteAnnotationsChanged(
        R.getReflection().getAnnotationOperand()->getOwner());
  if (TokenInjectionDump *Dump = TIS.getInjectionDump()) {
    SourceLocation Loc = Ctx.getMetafunctionCallRange().getBegin();
    Dump->recordText(
        Dump->levelOf(Loc), "remove",
        TokenInjectionDump::metafunctionName(Ctx.getCallingFunction()),
        TokenInjectionDump::entityName(Owner), Loc, /*Extra=*/"",
        TokenInjectionDump::annotationText(
            Ctx.getASTContext(),
            cast<CXX26AnnotationAttr>(R.getReflection().castAsAnnotation())));
  }
  Result = APValue(ReflectionValue());
  return true;
}

/// set_body(f, s) (__builtin_ti_edit op 4).
static bool evaluateSetBody(MetaContext &Ctx, TokenInjectionSema &TIS,
                            ArrayRef<MetaArg> Args, APValue &Result) {
  const APValue &F = Args[1].getValue();
  const FunctionDecl *FD = nullptr;
  if (F.isReflection()) {
    const ReflectionValue &R = F.getReflection();
    if (R.isDeclaration())
      FD = dyn_cast<FunctionDecl>(R.castAsDeclaration());
    else if (R.isTemplate())
      if (const auto *FTD = dyn_cast_or_null<FunctionTemplateDecl>(
              R.castAsTemplate().getAsTemplateDecl()))
        FD = FTD->getTemplatedDecl();
  }
  if (!FD) {
    Ctx.failHard(diag::note_ti_set_body_not_function);
    return false;
  }
  const TokenSequence *Body;
  if (!getSequence(Ctx, Args[2], Body))
    return false;
  if (Body->empty() ||
      !(Body->tokens().front().isOneOf(tok::l_brace, tok::kw_try) ||
        (Body->tokens().front().is(tok::colon) &&
         isa<CXXConstructorDecl>(FD)))) {
    Ctx.failHard(diag::note_ti_set_body_bad_start);
    return false;
  }
  if (!TIS.setBody(FD, Body, Ctx.getMetafunctionCallRange())) {
    Ctx.failHard(diag::note_ti_self_edit_not_own) << "set_body";
    Ctx.note(FD->getLocation(), diag::note_declared_at);
    return false;
  }
  if (TokenInjectionDump *CF = TIS.getClassFinalDump())
    CF->noteReplaced(
        FD, /*Body=*/true, Body,
        TokenInjectionDump::metafunctionName(Ctx.getCallingFunction()),
        Ctx.getMetafunctionCallRange().getBegin());
  if (TokenInjectionDump *Dump = TIS.getInjectionDump()) {
    SourceLocation Loc = Ctx.getMetafunctionCallRange().getBegin();
    Dump->record(Dump->levelOf(Loc), "set_body",
                 TokenInjectionDump::metafunctionName(Ctx.getCallingFunction()),
                 TokenInjectionDump::entityName(FD), Loc, /*Extra=*/"", Body);
  }
  Result = APValue(ReflectionValue());
  return true;
}

/// The variable, field or parameter whose initializer \p V reflects for
/// set_initializer (a variable template's: its variable); null for anything
/// else.
static const DeclaratorDecl *getInitializedEntity(const APValue &V) {
  if (!V.isReflection())
    return nullptr;
  const ReflectionValue &R = V.getReflection();
  const DeclaratorDecl *D = nullptr;
  if (R.isDeclaration())
    D = dyn_cast<DeclaratorDecl>(R.castAsDeclaration());
  else if (R.isTemplate()) {
    if (const auto *VTD = dyn_cast_or_null<VarTemplateDecl>(
            R.castAsTemplate().getAsTemplateDecl()))
      D = VTD->getTemplatedDecl();
  } else if (R.isParameter())
    D = R.castAsParameter();
  return D && isa<VarDecl, FieldDecl>(D) ? D : nullptr;
}

/// Says why the initializer of \p D cannot be set.
static void diagnoseInitializerNotOpen(MetaContext &Ctx,
                                       const DeclaratorDecl *D) {
  // A static data member declared in its class without 'inline' and without
  // an initializer is not open to any decorator.
  const auto *VD = dyn_cast<VarDecl>(D);
  // The default arguments of a specialization are those of its template.
  const auto *Fn = isa<ParmVarDecl>(D)
                       ? dyn_cast<FunctionDecl>(D->getDeclContext())
                       : nullptr;
  if (VD && !isa<ParmVarDecl>(VD) && VD->isStaticDataMember() &&
      VD->getLexicalDeclContext()->isRecord() && !VD->isInline() &&
      !VD->getAnyInitializer())
    Ctx.failHard(diag::note_ti_set_initializer_not_inline) << VD;
  else if (Fn && (Fn->isFunctionTemplateSpecialization() ||
                  Fn->getTemplateSpecializationKind() != TSK_Undeclared))
    Ctx.failHard(diag::note_ti_set_initializer_spec_param) << Fn;
  else
    Ctx.failHard(diag::note_ti_self_edit_not_own) << "set_initializer";
  Ctx.note(D->getLocation(), diag::note_declared_at);
}

/// set_initializer(v, s) (__builtin_ti_edit op 5).
static bool evaluateSetInitializer(MetaContext &Ctx, TokenInjectionSema &TIS,
                                   ArrayRef<MetaArg> Args, APValue &Result) {
  const DeclaratorDecl *D = getInitializedEntity(Args[1].getValue());
  if (!D) {
    Ctx.failHard(diag::note_ti_set_initializer_bad_entity);
    return false;
  }
  const TokenSequence *Init;
  if (!getSequence(Ctx, Args[2], Init))
    return false;
  // A brace-or-equal-initializer for a member declared in its class; '= e'
  // for a default argument.
  enum {
    Variable,
    InClass,
    DefaultArgument
  } Form = isa<ParmVarDecl>(D) ? DefaultArgument
           : isa<FieldDecl>(D) || D->getLexicalDeclContext()->isRecord()
               ? InClass
               : Variable;
  if (!Init->empty()) {
    const Token &First = Init->tokens().front();
    bool OK = First.is(tok::equal) ||
              (Form != DefaultArgument && First.is(tok::l_brace)) ||
              (Form == Variable && First.is(tok::l_paren));
    if (!OK) {
      Ctx.failHard(diag::note_ti_set_initializer_bad_start)
          << static_cast<unsigned>(Form);
      return false;
    }
  }
  if (!TIS.setInitializer(D, Init, Ctx.getMetafunctionCallRange())) {
    diagnoseInitializerNotOpen(Ctx, D);
    return false;
  }
  if (TokenInjectionDump *CF = TIS.getClassFinalDump())
    CF->noteReplaced(
        D, /*Body=*/false, Init,
        TokenInjectionDump::metafunctionName(Ctx.getCallingFunction()),
        Ctx.getMetafunctionCallRange().getBegin());
  if (TokenInjectionDump *Dump = TIS.getInjectionDump()) {
    SourceLocation Loc = Ctx.getMetafunctionCallRange().getBegin();
    Dump->record(Dump->levelOf(Loc), "set_initializer",
                 TokenInjectionDump::metafunctionName(Ctx.getCallingFunction()),
                 TokenInjectionDump::entityName(D), Loc, /*Extra=*/"", Init);
  }
  Result = APValue(ReflectionValue());
  return true;
}

/// annotate(e, v, d) (__builtin_ti_edit op 0).
static bool evaluateAnnotate(MetaContext &Ctx, TokenInjectionSema &TIS,
                             ArrayRef<MetaArg> Args, APValue &Result) {
  Decl *Entity = nullptr;
  if (Args[1].getValue().isReflection())
    Entity = getAnnotatableEntity(Args[1].getValue().getReflection());
  if (!Entity) {
    Ctx.failHard(diag::note_ti_annotate_bad_entity);
    return false;
  }
  const APValue &V = Args[2].getValue();
  if (!V.isReflection() ||
      !(V.getReflection().isValue() || V.getReflection().isObject()) ||
      !TIS.annotate(Entity, V.getReflection(), Args[3].getInt().getBoolValue(),
                    Ctx.getMetafunctionCallRange())) {
    Ctx.failHard(diag::note_ti_annotate_bad_value);
    return false;
  }
  if (TokenInjectionDump *CF = TIS.getClassFinalDump())
    CF->noteAnnotationsChanged(Entity);
  // The expansion log: the annotation added (the last one).
  if (TokenInjectionDump *Dump = TIS.getInjectionDump()) {
    const Decl *D = Entity;
    if (const auto *TD = dyn_cast<TemplateDecl>(D))
      D = TD->getTemplatedDecl();
    const CXX26AnnotationAttr *Added = nullptr;
    for (const auto *A : D->specific_attrs<CXX26AnnotationAttr>())
      if (!A->isRemoved())
        Added = A;
    SourceLocation Loc = Ctx.getMetafunctionCallRange().getBegin();
    Dump->recordText(
        Dump->levelOf(Loc), "annotate",
        TokenInjectionDump::metafunctionName(Ctx.getCallingFunction()),
        TokenInjectionDump::entityName(Entity), Loc, /*Extra=*/"",
        Added ? TokenInjectionDump::annotationText(Ctx.getASTContext(), Added)
              : "");
  }
  Result = APValue(ReflectionValue());
  return true;
}

/// __builtin_ti_edit(op, ...): an edit of an entity, an effect of the
/// evaluation (BuiltinsTokenInjection.td). 0 (e, v, d): annotate; 1 (t, a,
/// v): define_base; 2 (c, b, s): add_base; 3 (r): remove; 4 (f, s):
/// set_body; 5 (v, s): set_initializer.
static bool evaluateEdit(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                         APValue &Result) {
  int64_t Op = Args[0].getInt().getSExtValue();
  if (Op < 0 || Op > 5)
    return failBadOperation(Ctx, Op);
  // define_base makes a value: no effect.
  if (Op == 1)
    return evaluateDefineBase(Ctx, Args, Result);
  TokenInjectionSema *TIS = getEffectsHost(Ctx);
  if (!TIS)
    return false;
  static const char *const Names[] = {"annotate", "define_base",
                                      "add_base", "remove",
                                      "set_body", "set_initializer"};
  if (!getInjectionSource(Ctx, Names[Op]))
    return false;
  switch (Op) {
  case 0:
    return evaluateAnnotate(Ctx, *TIS, Args, Result);
  case 2:
    return evaluateAddBase(Ctx, *TIS, Args, Result);
  case 3:
    return evaluateRemove(Ctx, *TIS, Args, Result);
  case 4:
    return evaluateSetBody(Ctx, *TIS, Args, Result);
  default:
    return evaluateSetInitializer(Ctx, *TIS, Args, Result);
  }
}

/// __builtin_ti_edit_query(op, ...): 0 (r): is_open(r).
static bool evaluateEditQuery(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                              APValue &Result) {
  int64_t Op = Args[0].getInt().getSExtValue();
  if (Op != 0)
    return failBadOperation(Ctx, Op);
  const APValue &V = Args[1].getValue();
  const Decl *D = nullptr;
  if (V.isReflection()) {
    const ReflectionValue &R = V.getReflection();
    if (R.isType())
      D = R.castAsType().getCanonicalType()->getAsCXXRecordDecl();
    else if (R.isDeclaration())
      D = R.castAsDeclaration();
    else if (R.isTemplate())
      D = R.castAsTemplate().getAsTemplateDecl();
    else if (R.isParameter())
      D = R.castAsParameter();
  }
  bool Open = false;
  if (D) {
    MetaSema *MS = Ctx.requireMetaSema();
    if (!MS)
      return false;
    Open = MS->isOpenEntity(D);
  }
  Result = Ctx.makeBool(Open);
  return true;
}

/// __builtin_ti_macro_query(op): a property of the innermost macro call whose
/// expansion is being evaluated.
static bool evaluateMacroQuery(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                               APValue &Result) {
  int64_t Op = Args[0].getInt().getSExtValue();
  if (Op != 0)
    return failBadOperation(Ctx, Op);
  TokenInjectionSema *TIS = getEffectsHost(Ctx);
  if (!TIS)
    return false;
  std::optional<int64_t> V = TIS->macroCallQuery(Op);
  if (!V) {
    Ctx.failHard(diag::note_ti_macro_query_outside_call)
        << "std::meta::macro_receiver_is_arrow";
    return false;
  }
  Result = Ctx.makeInt(*V);
  return true;
}

bool meta::evaluateMetaTokenInjection(unsigned BuiltinID, MetaContext &Ctx,
                                      ArrayRef<MetaArg> Args, APValue &Result,
                                      bool &Handled) {
  // The builtins of BuiltinsTokenInjection.td's TokenInjectionBuiltin class.
  Handled =
      Ctx.getASTContext().BuiltinInfo.isTokenInjectionMetaBuiltin(BuiltinID);
  if (!Handled)
    return false;
  switch (BuiltinID) {
  case Builtin::BI__builtin_ti_token_seq:
    return evaluateTokenSeq(Ctx, Args, Result);
  case Builtin::BI__builtin_ti_token_query:
    return evaluateTokenQuery(Ctx, Args, Result);
  case Builtin::BI__builtin_ti_token_text:
    return evaluateTokenText(Ctx, Args, Result);
  case Builtin::BI__builtin_ti_inject:
    return evaluateInject(Ctx, Args);
  case Builtin::BI__builtin_ti_macro_query:
    return evaluateMacroQuery(Ctx, Args, Result);
  case Builtin::BI__builtin_ti_edit:
    return evaluateEdit(Ctx, Args, Result);
  case Builtin::BI__builtin_ti_edit_query:
    return evaluateEditQuery(Ctx, Args, Result);
  case Builtin::BI__builtin_ti_native:
    return evaluateNative(Ctx, Args, Result);
  case Builtin::BI__builtin_ti_native_type:
    return evaluateNativeType(Ctx, Args, Result);
  case Builtin::BI__builtin_ti_module:
    return evaluateModule(Ctx, Args, Result);
  case Builtin::BI__builtin_ti_module_query:
    return evaluateModuleQuery(Ctx, Args, Result);
  case Builtin::BI__builtin_ti_preprocessor:
    return evaluatePreprocessor(Ctx, Args, Result);
  case Builtin::BI__builtin_ti_preprocessor_query:
    return evaluatePreprocessorQuery(Ctx, Args, Result);
  case Builtin::BI__builtin_ti_preprocessor_text:
    return evaluatePreprocessorText(Ctx, Args, Result);
  case Builtin::BI__builtin_ti_native_ref:
    // Replaced when it is checked (SemaNative.cpp).
    return Ctx.failUnsupported();
  case Builtin::BI__builtin_ti_token_reflection:
  case Builtin::BI__builtin_ti_token_reflection_query:
    return evaluateTokenReflection(BuiltinID, Ctx, Args, Result);
  default:
    llvm_unreachable("token injection builtin without an evaluator: add its "
                     "case to evaluateMetaTokenInjection");
  }
}
