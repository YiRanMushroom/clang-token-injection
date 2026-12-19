//===--- TokenSequence.cpp - Token sequence values ------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "clang/AST/TokenSequence.h"
#include "clang/AST/APValue.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Expr.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/Reflection.h"
#include "clang/AST/TokenRecorder.h"
#include "clang/AST/TokenSequenceLexing.h"
#include "clang/AST/Type.h"
#include "clang/Basic/CharInfo.h"
#include "clang/Basic/IdentifierTable.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Basic/TargetInfo.h"
#include "clang/Basic/TextOrigin.h"
#include "clang/Basic/TokenKinds.h"
#include "clang/Lex/Lexer.h"
#include "llvm/ADT/APFloat.h"
#include "llvm/ADT/APInt.h"
#include "llvm/ADT/FoldingSet.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/MathExtras.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/raw_ostream.h"
#include <algorithm>

using namespace clang;

TokenSequence::Buffer *TokenSequence::makeBuffer(const ASTContext &C,
                                                 ArrayRef<Token> A,
                                                 ArrayRef<Token> B,
                                                 unsigned Capacity) {
  assert(A.size() + B.size() <= Capacity && "buffer too small");
  Token *Data = new (C) Token[Capacity];
  std::copy(B.begin(), B.end(), std::copy(A.begin(), A.end(), Data));
  return new (C) Buffer{Data, unsigned(A.size() + B.size()), Capacity, &C};
}

const TokenSequence *TokenSequence::createEmpty(const ASTContext &C) {
  return new (C) TokenSequence(nullptr, 0);
}

bool TokenSequence::followsDirectly(const ASTContext &C, const Token &A,
                                    const Token &B) {
  if (A.isAnnotation() || B.isAnnotation() || A.getLocation().isInvalid() ||
      B.getLocation().isInvalid())
    return false;
  // Two file locations: B follows A directly exactly when it starts where A
  // ends. A file's range of locations ends at least one past its last
  // character, so the end of A is never the start of another file: no lookup.
  if (A.getLocation().isFileID() && B.getLocation().isFileID())
    return A.getLocation().getLocWithOffset(A.getLength()) == B.getLocation();
  const SourceManager &SM = C.getSourceManager();
  auto [FA, OA] = SM.getDecomposedLoc(SM.getSpellingLoc(A.getLocation()));
  auto [FB, OB] = SM.getDecomposedLoc(SM.getSpellingLoc(B.getLocation()));
  return FA == FB && OA + A.getLength() == OB;
}

const TokenSequence *TokenSequence::create(const ASTContext &C,
                                           ArrayRef<Token> Toks,
                                           bool MarkJoints) {
  if (Toks.empty())
    return createEmpty(C);
  // A literal token of a macro read from a precompiled preamble or module
  // has no literal data (ASTReader::ReadToken): give it its spelling, which
  // equality and printing read.
  SmallVector<Token, 0> Fixed;
  for (unsigned I = 0, N = Toks.size(); I != N; ++I) {
    const Token &T = Toks[I];
    if (!T.isLiteral() || T.getLiteralData() || T.getLocation().isInvalid())
      continue;
    if (Fixed.empty())
      Fixed.assign(Toks.begin(), Toks.end());
    const SourceManager &SM = C.getSourceManager();
    bool Invalid = false;
    const char *Data =
        SM.getCharacterData(SM.getSpellingLoc(T.getLocation()), &Invalid);
    if (!Invalid)
      Fixed[I].setLiteralData(Data);
  }
  if (!Fixed.empty())
    Toks = Fixed;
  Buffer *B = makeBuffer(C, Toks, {}, Toks.size());
  if (MarkJoints)
    for (unsigned I = 0, N = Toks.size(); I + 1 < N; ++I)
      B->Data[I].setFlagValue(Token::JointWithNext,
                              followsDirectly(C, B->Data[I], B->Data[I + 1]));
  return new (C) TokenSequence(B, Toks.size());
}

// The append-in-place buffer with prefix views is adapted (design only; the
// code is written anew, the buffer state is kept per buffer instead of in a
// global map) from AppendTokenSequenceData in brevzin/llvm-project, branch
// compiler-explorer/barry, commit 954c3daea842,
// clang/lib/AST/Reflection.cpp:64-100.
const TokenSequence *TokenSequence::concat(const ASTContext &C,
                                           const TokenSequence *LHS,
                                           const TokenSequence *RHS) {
  if (RHS->empty())
    return LHS;
  if (LHS->empty())
    return RHS;
  unsigned N = LHS->Size + RHS->Size;
  Buffer *B = LHS->Buf;
  if (B->Used == LHS->Size && N <= B->Capacity) {
    // RHS may view this same buffer (ts += ts); it lies within the used
    // prefix, so it does not overlap what is written.
    ArrayRef<Token> R = RHS->tokens();
    std::copy(R.begin(), R.end(), B->Data + B->Used);
    // The last token of LHS has no next token in LHS: not joint there either.
    B->Data[LHS->Size - 1].clearFlag(Token::JointWithNext);
    B->Used = N;
    return new (C) TokenSequence(B, N);
  }
  Buffer *NewB =
      makeBuffer(C, LHS->tokens(), RHS->tokens(), std::max(2 * N, 16u));
  NewB->Data[LHS->Size - 1].clearFlag(Token::JointWithNext);
  return new (C) TokenSequence(NewB, N);
}

/// The digraph spelling of the punctuator kind \p K, or null if it has none.
static const char *getDigraphSpelling(tok::TokenKind K) {
  switch (K) {
  case tok::l_square:
    return "<:";
  case tok::r_square:
    return ":>";
  case tok::l_brace:
    return "<%";
  case tok::r_brace:
    return "%>";
  case tok::hash:
    return "%:";
  case tok::hashhash:
    return "%:%:";
  case tok::hashat:
    return "%:@";
  default:
    return nullptr;
  }
}

StringRef TokenSequence::spelling(const Token &Tok) {
  if (Tok.isAnnotation())
    return {};
  if (const IdentifierInfo *II = Tok.getIdentifierInfo())
    return II->getName();
  if (Tok.is(tok::raw_identifier))
    return Tok.getRawIdentifier();
  if (Tok.isLiteral() && Tok.getLiteralData())
    return StringRef(Tok.getLiteralData(), Tok.getLength());
  // A digraph keeps its spelling: '<:' is not '['.
  if (Tok.isDigraph())
    if (const char *D = getDigraphSpelling(Tok.getKind()))
      return D;
  if (const char *P = tok::getPunctuatorSpelling(Tok.getKind()))
    return P;
  if (const char *K = tok::getKeywordSpelling(Tok.getKind()))
    return K;
  return {};
}

//===----------------------------------------------------------------------===//
// Stray tokens (TokenSequenceLexing.h)
//===----------------------------------------------------------------------===//

std::optional<StrayToken> clang::getStrayToken(const Token &Tok,
                                               const SourceManager &SM) {
  if (Tok.isOneOf(tok::hash, tok::hashhash, tok::hashat))
    return StrayToken{false, TokenSequence::spelling(Tok).str()};
  if (Tok.isNot(tok::unknown))
    return std::nullopt;
  // Clang lexes a character that begins no token as one unknown token, and
  // an unterminated literal as one with the rest of the line. The stray
  // token is the character, or the quote; for a literal with a prefix
  // ("u8'x") it is the first character of the prefix.
  StringRef Text(SM.getCharacterData(Tok.getLocation()), Tok.getLength());
  unsigned char C = Text.empty() ? 0 : Text[0];
  if (C == '\'' || C == '"')
    return StrayToken{true, std::string(1, C)};
  if (isPrintable(C))
    return StrayToken{false, std::string(1, C)};
  if (C >= 0x80) // one code point
    return StrayToken{false, Text.str()};
  std::string Octal = "\\";
  llvm::raw_string_ostream(Octal) << llvm::format("%o", C);
  return StrayToken{false, Octal};
}

/// A buffer of \p Text named \p BufferName, included at \p IncludeLoc.
static FileID createTextBuffer(SourceManager &SM, StringRef Text,
                               StringRef BufferName,
                               SourceLocation IncludeLoc) {
  // An include location in an AST file (code of a module evaluated here)
  // cannot be written to an AST file of this translation unit: the buffer is
  // included at the start of the main file instead.
  if (IncludeLoc.isValid() &&
      SM.isLoadedSourceLocation(SM.getFileLoc(IncludeLoc)))
    IncludeLoc = SM.getLocForStartOfFile(SM.getMainFileID());
  return SM.createFileID(llvm::MemoryBuffer::getMemBufferCopy(Text, BufferName),
                         SrcMgr::C_User,
                         /*LoadedID=*/0, /*LoadedOffset=*/0, IncludeLoc);
}

/// A buffer of \p Text at \p Origin (lexTokenTextAt), and the number of
/// spaces before the text.
static std::pair<FileID, unsigned>
createOriginBuffer(SourceManager &SM, StringRef Text, const TextOrigin &Origin,
                   SourceLocation IncludeLoc) {
  unsigned Pad = Origin.Column > 1 ? Origin.Column - 1 : 0;
  std::string Padded(Pad, ' ');
  Padded += Text;
  FileID FID = createTextBuffer(SM, Padded, TextOriginBufferName, IncludeLoc);
  // The first line of the buffer is Origin.Line: a line note at its start
  // names the line after it (SourceManager::getPresumedLoc).
  SM.AddLineNote(SM.getLocForStartOfFile(FID), Origin.Line + 1,
                 SM.getLineTableFilenameID(Origin.File),
                 /*IsFileEntry=*/false, /*IsFileExit=*/false, SrcMgr::C_User);
  return {FID, Pad};
}

static bool lexBuffer(ASTContext &C, FileID FID, SmallVectorImpl<Token> &Out,
                      llvm::function_ref<bool(const StrayToken &)> OnStray);

bool clang::lexTokenText(ASTContext &C, StringRef Text, StringRef BufferName,
                         SourceLocation IncludeLoc, SmallVectorImpl<Token> &Out,
                         llvm::function_ref<bool(const StrayToken &)> OnStray) {
  return lexBuffer(
      C, createTextBuffer(C.getSourceManager(), Text, BufferName, IncludeLoc),
      Out, OnStray);
}

bool clang::lexTokenTextAt(
    ASTContext &C, StringRef Text, const TextOrigin &Origin,
    SourceLocation IncludeLoc, SmallVectorImpl<Token> &Out,
    llvm::function_ref<bool(const StrayToken &)> OnStray) {
  SourceManager &SM = C.getSourceManager();
  auto [FID, Pad] = createOriginBuffer(SM, Text, Origin, IncludeLoc);
  size_t First = Out.size();
  if (!lexBuffer(C, FID, Out, OnStray))
    return false;
  // The padding is not the text's: the first token has a leading space if
  // the text has one before it.
  if (Pad && Out.size() != First) {
    Token &T = Out[First];
    T.setFlagValue(Token::LeadingSpace,
                   SM.getFileOffset(T.getLocation()) > Pad);
  }
  return true;
}

SourceLocation clang::makeTextOriginLoc(ASTContext &C, const TextOrigin &Origin,
                                        SourceLocation IncludeLoc) {
  SourceManager &SM = C.getSourceManager();
  auto [FID, Pad] = createOriginBuffer(SM, " ", Origin, IncludeLoc);
  return SM.getLocForStartOfFile(FID).getLocWithOffset(Pad);
}

TextOrigin clang::advanceTextOrigin(TextOrigin Origin, StringRef Text) {
  for (char Ch : Text) {
    if (Ch == '\n') {
      ++Origin.Line;
      Origin.Column = 1;
    } else {
      ++Origin.Column;
    }
  }
  return Origin;
}

static bool lexBuffer(ASTContext &C, FileID FID, SmallVectorImpl<Token> &Out,
                      llvm::function_ref<bool(const StrayToken &)> OnStray) {
  SourceManager &SM = C.getSourceManager();
  Lexer L(FID, SM.getBufferOrFake(FID), SM, C.getLangOpts());
  while (true) {
    Token T;
    L.LexFromRawLexer(T);
    if (T.is(tok::eof))
      break;
    if (T.is(tok::raw_identifier)) {
      // As Preprocessor::LookUpIdentifierInfo: keywords get their kind.
      IdentifierInfo &II = C.Idents.get(T.getRawIdentifier());
      T.setIdentifierInfo(&II);
      T.setKind(II.getTokenID());
    } else if (std::optional<StrayToken> Stray = getStrayToken(T, SM)) {
      if (!OnStray(*Stray))
        return false;
      continue;
    }
    Out.push_back(T);
  }
  // The first token keeps the whitespace written before it: text
  // appended to a sequence, "x" then tokenize(" = y"), displays as x = y.
  return true;
}

//===----------------------------------------------------------------------===//
// Source text (TokenSequenceLexing.h)
//===----------------------------------------------------------------------===//

/// Where the token at \p L was written: through token injections (the
/// tokens of a region parsed at an instantiation, a macro call's
/// arguments), not through a preprocessor macro expansion (invalid).
static SourceLocation writtenLocation(const SourceManager &SM,
                                      SourceLocation L) {
  while (L.isMacroID()) {
    const SrcMgr::ExpansionInfo &E =
        SM.getSLocEntry(SM.getFileID(L)).getExpansion();
    if (E.getKind() == SrcMgr::ExpansionKind::Macro)
      return SourceLocation();
    L = SM.getImmediateSpellingLoc(L);
  }
  return L;
}

/// The written text of \p Toks (the first case of getSourceText).
static std::optional<std::string> getWrittenText(const ASTContext &C,
                                                 ArrayRef<Token> Toks) {
  const SourceManager &SM = C.getSourceManager();
  SmallVector<SourceLocation, 16> Locs;
  for (const Token &T : Toks) {
    SourceLocation L = writtenLocation(SM, T.getLocation());
    if (L.isInvalid())
      return std::nullopt;
    Locs.push_back(L);
  }
  auto [FID, Begin] = SM.getDecomposedLoc(Locs.front());
  if (!SM.getFileEntryRefForID(FID))
    return std::nullopt;
  bool Invalid = false;
  StringRef Buf = SM.getBufferData(FID, &Invalid);
  if (Invalid)
    return std::nullopt;
  // Lexed from the first token on, the text has to give these tokens, where
  // they are: so nothing is left out, nothing comes from elsewhere, and the
  // order is that of the source.
  Lexer L(SM.getLocForStartOfFile(FID), C.getLangOpts(), Buf.begin(),
          Buf.begin() + Begin, Buf.end());
  unsigned End = Begin;
  for (size_t I = 0; I != Toks.size(); ++I) {
    const Token &T = Toks[I];
    auto [TokFID, Offset] = SM.getDecomposedLoc(Locs[I]);
    Token R;
    L.LexFromRawLexer(R);
    if (TokFID != FID || R.is(tok::eof) ||
        SM.getFileOffset(R.getLocation()) != Offset)
      return std::nullopt;
    if (Lexer::getSpelling(R, SM, C.getLangOpts()) !=
        TokenSequence::spelling(T))
      return std::nullopt;
    End = Offset + R.getLength();
  }
  return Buf.substr(Begin, End - Begin).str();
}

std::optional<std::string> clang::getSourceText(const ASTContext &C,
                                                ArrayRef<Token> Toks,
                                                const TokenRecorder *TU) {
  if (Toks.empty())
    return std::string();
  for (const Token &T : Toks)
    if (T.isAnnotation() || T.getLocation().isInvalid())
      return std::nullopt;
  if (std::optional<std::string> Written = getWrittenText(C, Toks))
    return Written;
  if (!TU)
    return std::nullopt;
  std::optional<unsigned> First = TU->find(Toks.front().getLocation());
  ArrayRef<Token> All = TU->tokens();
  if (!First || *First + Toks.size() > All.size())
    return std::nullopt;
  ArrayRef<Token> Run = All.slice(*First, Toks.size());
  for (size_t I = 0; I != Toks.size(); ++I)
    if (Run[I].getLocation() != Toks[I].getLocation() ||
        TokenSequence::spelling(Run[I]) != TokenSequence::spelling(Toks[I]))
      return std::nullopt;
  std::string Text;
  llvm::raw_string_ostream OS(Text);
  TokenSequence::create(C, Toks)->print(OS, C);
  return Text;
}

//===----------------------------------------------------------------------===//
// Bound tokens and classification
//===----------------------------------------------------------------------===//

Token TokenSequence::makeBoundToken(const ASTContext &C, QualType T,
                                    const APValue &V, SourceLocation Loc) {
  auto *OVE = new (C) OpaqueValueExpr(Loc, T, VK_PRValue);
  Token Tok;
  Tok.startToken();
  Tok.setKind(tok::annot_primary_expr);
  Tok.setLocation(Loc);
  Tok.setAnnotationEndLoc(Loc);
  Tok.setAnnotationValue(ConstantExpr::Create(C, OVE, V));
  return Tok;
}

const ConstantExpr *TokenSequence::getBoundValue(const Token &Tok) {
  if (!Tok.is(tok::annot_primary_expr) || !Tok.getAnnotationValue())
    return nullptr;
  const auto *CE = dyn_cast<ConstantExpr>(
      static_cast<const Expr *>(Tok.getAnnotationValue()));
  return CE && CE->hasAPValueResult() ? CE : nullptr;
}

bool TokenSequence::isEntityToken(const Token &Tok) {
  const ConstantExpr *CE = getBoundValue(Tok);
  return CE && CE->getType()->isMetaInfoType();
}

bool TokenSequence::isValueToken(const Token &Tok) {
  const ConstantExpr *CE = getBoundValue(Tok);
  return CE && !CE->getType()->isMetaInfoType();
}

Token TokenSequence::makeElementToken(const ASTContext &C, Expr *E,
                                      StringRef Text, SourceLocation Loc) {
  auto *PO = new (C) ParsedOperand;
  PO->E = E;
  PO->Element = true;
  char *Buf = new (C) char[Text.size()];
  std::copy(Text.begin(), Text.end(), Buf);
  PO->Text = StringRef(Buf, Text.size());
  Token Tok;
  Tok.startToken();
  Tok.setKind(tok::annot_ti_parsed_operand);
  Tok.setLocation(Loc);
  Tok.setAnnotationEndLoc(Loc);
  Tok.setAnnotationValue(PO);
  // What a raw-token argument list or a token sequence literal that takes
  // the token keeps: the token itself.
  PO->Tokens = ArrayRef<Token>(new (C) Token(Tok), 1);
  return Tok;
}

const ParsedOperand *TokenSequence::getParsedOperand(const Token &Tok) {
  return Tok.is(tok::annot_ti_parsed_operand)
             ? static_cast<const ParsedOperand *>(Tok.getAnnotationValue())
             : nullptr;
}

TokenClass TokenSequence::classify(const Token &Tok) {
  if (Tok.isAnnotation())
    return TokenClass::Annotation;
  tok::TokenKind K = Tok.getKind();
  if (K == tok::identifier || K == tok::raw_identifier)
    return TokenClass::Identifier;
  if (tok::isLiteral(K))
    return TokenClass::Literal;
  // 'and', 'bitor', ... keep their identifier; they are keywords here.
  if (const IdentifierInfo *II = Tok.getIdentifierInfo();
      II && II->isCPlusPlusOperatorKeyword())
    return TokenClass::Keyword;
  if (tok::getKeywordSpelling(K))
    return TokenClass::Keyword;
  if (tok::getPunctuatorSpelling(K))
    return TokenClass::Punctuator;
  return TokenClass::Unknown;
}

//===----------------------------------------------------------------------===//
// Equality
//===----------------------------------------------------------------------===//

/// The type a standard integer suffix gives, as a key, or a user-defined
/// suffix verbatim.
static std::string integerSuffixKey(StringRef Suffix) {
  std::string L = Suffix.lower();
  StringRef R(L);
  bool U = R.consume_front("u");
  unsigned Long = R.consume_front("ll") ? 2 : R.consume_front("l") ? 1 : 0;
  bool Z = !Long && R.consume_front("z");
  if (!U)
    U = R.consume_front("u");
  if (!R.empty())
    return ("ud:" + Suffix).str();
  return ("u" + Twine(U) + "l" + Twine(Long) + "z" + Twine(Z)).str();
}

static std::string floatingSuffixKey(StringRef Suffix) {
  std::string L = Suffix.lower();
  if (L.empty() || L == "f" || L == "l" || L == "f16" || L == "f32" ||
      L == "f64" || L == "f128" || L == "bf16")
    return L;
  return ("ud:" + Suffix).str();
}

std::string TokenSequence::getNumericLiteralKey(StringRef Spelling) {
  std::string Str;
  for (char Ch : Spelling)
    if (Ch != '\'')
      Str += Ch;
  StringRef R(Str);
  bool Hex = R.starts_with_insensitive("0x");
  bool Bin = R.starts_with_insensitive("0b");
  size_t DigitsBegin = Hex || Bin ? 2 : 0, I = DigitsBegin;
  auto IsDigit = [&](char Ch) { return Hex ? isHexDigit(Ch) : isDigit(Ch); };
  while (I < R.size() && IsDigit(R[I]))
    ++I;
  bool IsFloat = false;
  if (!Bin) {
    if (I < R.size() && R[I] == '.') {
      IsFloat = true;
      for (++I; I < R.size() && IsDigit(R[I]);)
        ++I;
    }
    if (I < R.size() && toLowercase(R[I]) == (Hex ? 'p' : 'e')) {
      size_t J = I + 1;
      if (J < R.size() && (R[J] == '+' || R[J] == '-'))
        ++J;
      if (J < R.size() && isDigit(R[J])) {
        IsFloat = true;
        for (I = J; I < R.size() && isDigit(R[I]);)
          ++I;
      }
    }
  }
  StringRef Num = R.substr(0, I), Suffix = R.substr(I);
  if (Num.size() <= DigitsBegin || Num == ".")
    return {};
  if (IsFloat) {
    llvm::APFloat F(llvm::APFloat::IEEEquad());
    auto Status = F.convertFromString(Num, llvm::APFloat::rmNearestTiesToEven);
    if (!Status) {
      llvm::consumeError(Status.takeError());
      return {};
    }
    SmallString<40> Bits;
    F.bitcastToAPInt().toStringUnsigned(Bits, 16);
    return ("f" + Bits + "|" + floatingSuffixKey(Suffix)).str();
  }
  unsigned Radix = Hex                               ? 16
                   : Bin                             ? 2
                   : Num.size() > 1 && Num[0] == '0' ? 8
                                                     : 10;
  llvm::APInt V;
  if (Num.substr(DigitsBegin).getAsInteger(Radix, V))
    return {};
  return "i" + llvm::toString(V, 10, /*Signed=*/false) + "|" +
         integerSuffixKey(Suffix);
}

namespace {
/// An integer or floating literal: its value and the type [lex.icon] and
/// [lex.fcon] give it (null for a user-defined literal, an extended floating
/// type or an integer no standard type holds).
struct NumericLiteral {
  bool Valid = false;
  bool IsFloat = false;
  llvm::APInt Int;
  std::optional<llvm::APFloat> Float;
  QualType Type;
};
} // namespace

/// The type of the integer literal of value \p V, written with \p Suffix
/// (lowercase, standard) in radix \p Radix ([lex.icon] table 8); null if
/// none holds it.
static QualType integerLiteralType(const ASTContext &C, const llvm::APInt &V,
                                   StringRef Suffix, unsigned Radix) {
  bool U = Suffix.contains('u');
  bool Z = Suffix.contains('z');
  unsigned Long = Suffix.contains("ll") ? 2 : Suffix.contains('l') ? 1 : 0;
  bool Decimal = Radix == 10;
  SmallVector<QualType, 6> Candidates;
  auto Add = [&](QualType S, QualType Uns) {
    if (!U)
      Candidates.push_back(S);
    if (U || !Decimal)
      Candidates.push_back(Uns);
  };
  if (Z) {
    Add(C.getSignedSizeType(), C.getSizeType());
  } else {
    if (Long == 0)
      Add(C.IntTy, C.UnsignedIntTy);
    if (Long <= 1)
      Add(C.LongTy, C.UnsignedLongTy);
    Add(C.LongLongTy, C.UnsignedLongLongTy);
  }
  for (QualType T : Candidates) {
    unsigned Width = C.getIntWidth(T);
    bool Signed = T->isSignedIntegerType();
    if (V.getActiveBits() <= (Signed ? Width - 1 : Width))
      return T;
  }
  return QualType();
}

/// Whether \p S is a bit-precise suffix of C++ (__wb, __WB, with u or U
/// before, after the underscores or at the end, as the lexer reads it), and
/// then whether it is unsigned.
static std::optional<bool> bitIntSuffix(StringRef S) {
  auto IsU = [](char Ch) { return Ch == 'u' || Ch == 'U'; };
  bool U = false;
  if (!S.empty() && IsU(S[0]) && S.substr(1).starts_with("__")) {
    U = true;
    S = S.drop_front();
  }
  if (!S.consume_front("__"))
    return std::nullopt;
  if (!U && !S.empty() && IsU(S[0])) {
    U = true;
    S = S.drop_front();
  } else if (!U && S.size() == 3 && IsU(S[2])) {
    U = true;
    S = S.drop_back();
  }
  if (S != "wb" && S != "WB")
    return std::nullopt;
  return U;
}

/// The length of the number at the start of \p R, a numeric literal without
/// digit separators, before its suffix; sets \p IsFloat if it is a floating
/// literal. \p DigitsBegin: where the digits begin (after 0x or 0b).
static size_t numberLength(StringRef R, bool Hex, bool Bin, size_t DigitsBegin,
                           bool &IsFloat) {
  size_t I = DigitsBegin;
  auto IsDigit = [&](char Ch) { return Hex ? isHexDigit(Ch) : isDigit(Ch); };
  while (I < R.size() && IsDigit(R[I]))
    ++I;
  if (Bin)
    return I;
  if (I < R.size() && R[I] == '.') {
    IsFloat = true;
    for (++I; I < R.size() && IsDigit(R[I]);)
      ++I;
  }
  if (I < R.size() && toLowercase(R[I]) == (Hex ? 'p' : 'e')) {
    size_t J = I + 1;
    if (J < R.size() && (R[J] == '+' || R[J] == '-'))
      ++J;
    if (J < R.size() && isDigit(R[J])) {
      IsFloat = true;
      for (I = J; I < R.size() && isDigit(R[I]);)
        ++I;
    }
  }
  return I;
}

/// Sets the value and type of the floating literal \p Num with the suffix
/// \p S (lower case) in \p L.
static void analyzeFloatLiteral(const ASTContext &C, StringRef Num, StringRef S,
                                NumericLiteral &L) {
  QualType T = S.empty()     ? C.DoubleTy
               : S == "f"    ? C.FloatTy
               : S == "l"    ? C.LongDoubleTy
               : S == "f16"  ? C.Float16Ty
               : S == "bf16" ? C.BFloat16Ty
               : S == "q" && C.getTargetInfo().hasFloat128Type() ? C.Float128Ty
                                                                 : QualType();
  if (T.isNull())
    return;
  llvm::APFloat F(C.getFloatTypeSemantics(T));
  auto Status = F.convertFromString(Num, llvm::APFloat::rmNearestTiesToEven);
  if (!Status) {
    llvm::consumeError(Status.takeError());
    return;
  }
  L.Float = F;
  L.Type = T;
  L.Valid = true;
}

/// Sets the type of the integer literal of value L.Int with the suffix
/// \p Suffix as written in \p L.
static void analyzeIntegerSuffix(const ASTContext &C, StringRef Suffix,
                                 unsigned Radix, NumericLiteral &L) {
  // A bit-precise literal (__wb, __uwb): the least width that holds the
  // value, one more bit when it is signed (as Sema gives it).
  if (std::optional<bool> Unsigned =
          C.getLangOpts().CPlusPlus ? bitIntSuffix(Suffix) : std::nullopt) {
    unsigned Width =
        std::max(L.Int.getActiveBits(), 1u) + (*Unsigned ? 0u : 1u);
    if (Width > C.getTargetInfo().getMaxBitIntWidth())
      return;
    L.Int = L.Int.zextOrTrunc(Width);
    L.Type = C.getBitIntType(*Unsigned, Width);
    L.Valid = true;
    return;
  }
  // u, l, ll, z and their combinations, in either order ([lex.icon]).
  static constexpr StringRef Standard[] = {"",    "u",   "l", "ul", "lu", "ll",
                                           "ull", "llu", "z", "uz", "zu"};
  std::string S = Suffix.lower();
  if (!llvm::is_contained(Standard, StringRef(S)) || Suffix.contains("lL") ||
      Suffix.contains("Ll"))
    return;
  L.Type = integerLiteralType(C, L.Int, S, Radix);
  L.Valid = !L.Type.isNull();
}

/// Analyzes the spelling of a numeric literal token.
static NumericLiteral analyzeNumericLiteral(const ASTContext &C,
                                            StringRef Spelling) {
  NumericLiteral L;
  std::string Str;
  for (char Ch : Spelling)
    if (Ch != '\'')
      Str += Ch;
  StringRef R(Str);
  bool Hex = R.starts_with_insensitive("0x");
  bool Bin = R.starts_with_insensitive("0b");
  size_t DigitsBegin = Hex || Bin ? 2 : 0;
  size_t Length = numberLength(R, Hex, Bin, DigitsBegin, L.IsFloat);
  StringRef Num = R.substr(0, Length), Suffix = R.substr(Length);
  if (Num.size() <= DigitsBegin || Num == ".")
    return L;
  if (L.IsFloat) {
    analyzeFloatLiteral(C, Num, Suffix.lower(), L);
    return L;
  }
  unsigned Radix = Hex                               ? 16
                   : Bin                             ? 2
                   : Num.size() > 1 && Num[0] == '0' ? 8
                                                     : 10;
  if (Num.substr(DigitsBegin).getAsInteger(Radix, L.Int))
    return L;
  analyzeIntegerSuffix(C, Suffix, Radix, L);
  return L;
}

bool TokenSequence::getNumericLiteralValue(const ASTContext &C,
                                           StringRef Spelling, QualType &Type,
                                           APValue &Value) {
  NumericLiteral L = analyzeNumericLiteral(C, Spelling);
  if (!L.Valid)
    return false;
  Type = L.Type;
  if (L.IsFloat)
    Value = APValue(*L.Float);
  else
    Value = APValue(llvm::APSInt(L.Int.zextOrTrunc(C.getIntWidth(L.Type)),
                                 L.Type->isUnsignedIntegerType()));
  return true;
}

/// The suffix printed for a literal of type \p T.
static StringRef literalSuffix(const ASTContext &C, QualType T) {
  T = C.getCanonicalType(T);
  if (const auto *BT = T->getAs<BuiltinType>()) {
    switch (BT->getKind()) {
    case BuiltinType::UInt:
      return "u";
    case BuiltinType::Long:
      return "l";
    case BuiltinType::ULong:
      return "ul";
    case BuiltinType::LongLong:
      return "ll";
    case BuiltinType::ULongLong:
      return "ull";
    case BuiltinType::Float:
      return "f";
    case BuiltinType::LongDouble:
      return "l";
    case BuiltinType::Float16:
      return "f16";
    case BuiltinType::BFloat16:
      return "bf16";
    case BuiltinType::Float128:
      return "q";
    default:
      break;
    }
  }
  return "";
}

/// A floating value as tokens print it: as many significant digits as the type
/// needs to round-trip (max_digits10), trailing zeros dropped, one digit kept
/// after the point; an exponent without leading zeros (1.5e+0,
/// 1.0000000000000001e-1); zero as 0.0.
static void printFloatValue(raw_ostream &OS, const llvm::APFloat &F) {
  if (F.isZero()) {
    OS << (F.isNegative() ? "-0.0" : "0.0");
    return;
  }
  unsigned Precision = llvm::APFloat::semanticsPrecision(F.getSemantics());
  // max_digits10 = ceil(1 + p * log10(2)).
  unsigned Digits = 1 + (Precision * 30103 + 99999) / 100000;
  SmallString<64> Str;
  F.toString(Str, Digits, /*FormatMaxPadding=*/0, /*TruncateZero=*/true);
  for (char &Ch : Str)
    if (Ch == 'E')
      Ch = 'e';
  OS << Str;
}

/// A constant of type \p T as a token prints it: a floating value as
/// a literal with its suffix (1.5e+0, 1.5e+0f16), a character as a character
/// literal with its encoding prefix ('a', u8'b', L'c'), others as the value
/// (an enumeration value as its enumerator, also inside a class value).
static void printConstant(raw_ostream &OS, const ASTContext &C, QualType T,
                          const APValue &V) {
  if (V.isFloat()) {
    printFloatValue(OS, V.getFloat());
    OS << literalSuffix(C, T);
    return;
  }
  if (V.isInt() && T->isAnyCharacterType()) {
    const auto *BT = T->castAs<BuiltinType>();
    switch (BT->getKind()) {
    case BuiltinType::Char8:
      OS << "u8";
      break;
    case BuiltinType::Char16:
      OS << 'u';
      break;
    case BuiltinType::Char32:
      OS << 'U';
      break;
    case BuiltinType::WChar_S:
    case BuiltinType::WChar_U:
      OS << 'L';
      break;
    default:
      break;
    }
    uint64_t Ch = V.getInt().getZExtValue() &
                  llvm::maskTrailingOnes<uint64_t>(C.getTypeSize(T));
    OS << '\'';
    if (Ch == '\'' || Ch == '\\')
      OS << '\\' << static_cast<char>(Ch);
    else if (Ch < 0x80 && isPrintable(static_cast<char>(Ch)))
      OS << static_cast<char>(Ch);
    else if (Ch < 0x100)
      OS << '\\' << llvm::format("%03o", static_cast<unsigned>(Ch));
    else
      OS << "\\U" << llvm::format("%08x", static_cast<unsigned>(Ch));
    OS << '\'';
    return;
  }
  PrintingPolicy Policy = C.getPrintingPolicy();
  Policy.UseEnumeratorsInValues = true;
  V.printPretty(OS, Policy, T, &C);
}

static void profileBound(llvm::FoldingSetNodeID &ID, const ConstantExpr *CE) {
  ID.AddPointer(
      CE->getType().getCanonicalType().getUnqualifiedType().getAsOpaquePtr());
  CE->getAPValueResult().Profile(ID);
}

/// What identifies a token that is not an annotation: a numeric literal of a
/// standard type its type and value, another one (user-defined, extended
/// floating type) the key of its spelling, others their spelling.
static std::string tokenKey(const ASTContext &C, const Token &T) {
  // An alternative token (`<%`, `and`) is the token it stands for.
  if (const char *P = tok::getPunctuatorSpelling(T.getKind()))
    return ("p" + StringRef(P)).str();
  StringRef S = TokenSequence::spelling(T);
  if (T.is(tok::numeric_constant)) {
    NumericLiteral L = analyzeNumericLiteral(C, S);
    if (L.Valid) {
      std::string K;
      llvm::raw_string_ostream OS(K);
      OS << (L.IsFloat ? "f" : "i") << L.Type.getCanonicalType().getAsString()
         << '|';
      if (L.IsFloat)
        OS << llvm::toString(L.Float->bitcastToAPInt(), 16, false);
      else
        OS << llvm::toString(L.Int, 10, false);
      return K;
    }
    if (std::string K = TokenSequence::getNumericLiteralKey(S); !K.empty())
      return K;
  }
  return ("s" + S).str();
}

bool TokenSequence::tokensEqual(const ASTContext &C, const Token &A,
                                const Token &B) {
  if (A.getKind() != B.getKind())
    return false;
  if (A.isAnnotation()) {
    const ConstantExpr *CA = getBoundValue(A), *CB = getBoundValue(B);
    if (CA && CB) {
      llvm::FoldingSetNodeID L, R;
      profileBound(L, CA);
      profileBound(R, CB);
      return L == R;
    }
    return A.getAnnotationValue() == B.getAnnotationValue();
  }
  // The same punctuator, also when one is spelled as an alternative token.
  if (tok::getPunctuatorSpelling(A.getKind()) || spelling(A) == spelling(B))
    return true;
  return A.is(tok::numeric_constant) && tokenKey(C, A) == tokenKey(C, B);
}

bool TokenSequence::isIdentical(const TokenSequence &Other) const {
  if (this == &Other)
    return true;
  if (Size != Other.Size)
    return false;
  ArrayRef<Token> A = tokens(), B = Other.tokens();
  for (unsigned I = 0; I != Size; ++I)
    if (!tokensEqual(*Buf->Ctx, A[I], B[I]))
      return false;
  return true;
}

void TokenSequence::Profile(llvm::FoldingSetNodeID &ID) const {
  ID.AddInteger(Size);
  for (const Token &T : tokens()) {
    ID.AddInteger(T.getKind());
    if (const ConstantExpr *CE = getBoundValue(T))
      profileBound(ID, CE);
    else if (T.isAnnotation())
      ID.AddPointer(T.getAnnotationValue());
    else
      ID.AddString(tokenKey(*Buf->Ctx, T));
  }
}

/// Whether the text \p P ends with a number (a pp-number: 1, 1.5e, .5).
static bool endsWithNumber(StringRef P) {
  size_t I = P.size();
  while (I && (isAsciiIdentifierContinue(P[I - 1]) || P[I - 1] == '.' ||
               P[I - 1] == '\''))
    --I;
  StringRef Run = P.substr(I);
  return !Run.empty() && (isDigit(Run[0]) ||
                          (Run.size() > 1 && Run[0] == '.' && isDigit(Run[1])));
}

/// Whether the punctuator text \p Joined begins a punctuator, in its primary
/// spelling or as a digraph.
static bool beginsPunctuator(StringRef Joined) {
  for (unsigned K = 0; K != tok::NUM_TOKENS; ++K) {
    if (const char *S = tok::getPunctuatorSpelling(tok::TokenKind(K)))
      if (StringRef(S).starts_with(Joined))
        return true;
    if (const char *D = getDigraphSpelling(tok::TokenKind(K)))
      if (StringRef(D).starts_with(Joined))
        return true;
  }
  return false;
}

/// Whether the text \p P of a token followed directly by the text \p C of the
/// next one could lex differently from the two tokens.
static bool textsMerge(StringRef P, StringRef C) {
  if (P.empty() || C.empty())
    return false;
  auto IsWordChar = [](char Ch) {
    return isAlphanumeric(Ch) || Ch == '_' || Ch == '$' ||
           static_cast<unsigned char>(Ch) >= 0x80;
  };
  // Identifiers, keywords and numbers merge; so do a word and a literal
  // (a prefix or suffix such as u8"x" or 1_km).
  if (IsWordChar(P.back()) &&
      (IsWordChar(C.front()) || C.front() == '"' || C.front() == '\''))
    return true;
  if ((P.back() == '"' || P.back() == '\'') && IsWordChar(C.front()))
    return true;
  // A number followed by '.' or, after an exponent, a sign extends it (1. or
  // 1e+). The text decides: a bound value prints as a number too.
  if (endsWithNumber(P) &&
      (C.front() == '.' || ((C.front() == '+' || C.front() == '-') &&
                            StringRef("eEpP").contains(P.back()))))
    return true;
  // Two punctuators: whether the first one plus the next character starts
  // a longer punctuator or a digraph (+ +, - >, < <, : :, . . ., < :, % >).
  if (!isAlphanumeric(P.back()) && !isAlphanumeric(C.front())) {
    if (beginsPunctuator((P + C.substr(0, 1)).str()))
      return true;
    // Comments: '/' followed by '/' or '*'.
    if (P.back() == '/' && (C.front() == '/' || C.front() == '*'))
      return true;
  }
  return false;
}

/// Whether \p T is a word for the spacing of printed tokens: identifiers,
/// keywords (also 'and' and the other alternative operator spellings),
/// literals and bound tokens; punctuators and unknown tokens are not.
static bool isWordToken(const Token &T) {
  switch (TokenSequence::classify(T)) {
  case TokenClass::Identifier:
  case TokenClass::Keyword:
  case TokenClass::Literal:
  case TokenClass::Annotation:
    return true;
  default:
    return false;
  }
}

/// Parentheses, brackets and braces in their primary spelling, commas and
/// semicolons: no space is printed next to them.
static bool isInertToken(const Token &T) {
  if (T.isDigraph())
    return false;
  switch (T.getKind()) {
  case tok::l_paren:
  case tok::r_paren:
  case tok::l_square:
  case tok::r_square:
  case tok::l_brace:
  case tok::r_brace:
  case tok::comma:
  case tok::semi:
    return true;
  default:
    return false;
  }
}

/// Whether a space is printed between \p Prev (text \p P) and \p Cur (text
/// \p C): where the source
/// had one; otherwise none next to an inert token; between two words or two
/// punctuators; between a word and a punctuator only next to a numeric
/// literal (1 . 5, 1 - 1). And always where the two texts written together
/// would lex differently, which the rules above miss in a few cases ('-' before
/// the value token -1, the value token 1 before '.', '[' before ':').
static bool needsSpace(const Token &Prev, StringRef P, const Token &Cur,
                       StringRef C) {
  if (Cur.hasLeadingSpace())
    return true;
  if (!isInertToken(Prev) && !isInertToken(Cur) &&
      (isWordToken(Prev) == isWordToken(Cur) ||
       Prev.is(tok::numeric_constant) || Cur.is(tok::numeric_constant)))
    return true;
  return textsMerge(P, C);
}

namespace {
/// The line breaks and indentation of printed tokens
/// (TokenSequence::PrintLines), and the braces, parentheses and brackets
/// open at each token.
class TokenLayout {
  /// The open braces: a block, a braced list or an empty block.
  enum BraceKind { Block, List, Empty };
  raw_ostream &OS;
  bool Lines;
  SmallVector<BraceKind, 16> Braces;
  unsigned Depth = 0;   // open blocks
  unsigned Nesting = 0; // open parentheses and brackets
  bool LineStart = true;
  /// Of the token being printed: whether it is in a braced list, and
  /// whether it closes a block.
  bool InList = false, ClosesBlock = false;

  void endLine() {
    if (!LineStart)
      OS << '\n';
    LineStart = true;
  }

public:
  TokenLayout(raw_ostream &OS, bool Lines) : OS(OS), Lines(Lines) {}

  /// Before the token \p T. A closing brace ends what its opening brace
  /// began; a block's closing brace goes on a line of its own, one level
  /// out.
  void before(const Token &T) {
    InList = !Braces.empty() && Braces.back() == List;
    ClosesBlock = false;
    if (!T.is(tok::r_brace) || Braces.empty())
      return;
    BraceKind K = Braces.pop_back_val();
    ClosesBlock = K != List;
    if (Lines && K == Block) {
      if (Depth)
        --Depth;
      endLine();
    }
  }

  /// Whether the token starts a line; it is then indented.
  bool startsLine() {
    if (!Lines || !LineStart)
      return false;
    OS.indent(2 * Depth);
    return true;
  }

  /// After the token \p T, which follows \p Prev; \p Next is the kind of the
  /// token after it.
  void after(const Token &T, const Token *Prev, tok::TokenKind Next) {
    LineStart = false;
    switch (T.getKind()) {
    case tok::l_paren:
    case tok::l_square:
      ++Nesting;
      break;
    case tok::r_paren:
    case tok::r_square:
      if (Nesting)
        --Nesting;
      break;
    case tok::l_brace: {
      bool IsList = Nesting || InList ||
                    (Prev && Prev->isOneOf(tok::equal, tok::comma, tok::l_paren,
                                           tok::l_square, tok::kw_return));
      BraceKind K = IsList ? List : Next == tok::r_brace ? Empty : Block;
      Braces.push_back(K);
      if (Lines && K == Block) {
        ++Depth;
        endLine();
      }
      break;
    }
    case tok::r_brace:
      if (Lines && ClosesBlock &&
          !llvm::is_contained({tok::semi, tok::comma, tok::r_paren}, Next))
        endLine();
      break;
    case tok::semi:
      if (Lines && !Nesting && !InList)
        endLine();
      break;
    case tok::colon:
      // After an access label.
      if (Lines && Prev &&
          Prev->isOneOf(tok::kw_public, tok::kw_protected, tok::kw_private))
        endLine();
      break;
    default:
      break;
    }
  }
};
} // namespace

/// Prints \p Toks; \p Spell(T, Mark) gives the text of each token, and in
/// \p Mark a comment printed after it (not taken into account for the
/// spacing). \p Lines: line breaks and indentation as
/// TokenSequence::PrintLines describes.
template <class SpellFn>
static void printTokens(raw_ostream &OS, ArrayRef<Token> Toks,
                        bool SpaceAnnotations, bool Lines, SpellFn Spell) {
  TokenLayout Layout(OS, Lines);
  const Token *Prev = nullptr;
  std::string PrevText;
  for (size_t I = 0, N = Toks.size(); I != N; ++I) {
    const Token &T = Toks[I];
    Layout.before(T);
    std::string Mark;
    std::string Text = Spell(T, Mark);
    if (!Layout.startsLine() && Prev &&
        ((SpaceAnnotations && (Prev->isAnnotation() || T.isAnnotation())) ||
         needsSpace(*Prev, PrevText, T, Text)))
      OS << ' ';
    OS << Text << Mark;
    Layout.after(T, Prev, I + 1 != N ? Toks[I + 1].getKind() : tok::eof);
    Prev = &T;
    PrevText = std::move(Text);
  }
}

void TokenSequence::print(raw_ostream &OS) const {
  printTokens(
      OS, tokens(), /*SpaceAnnotations=*/true, /*Lines=*/false,
      [](const Token &T, std::string &) {
        if (T.isAnnotation())
          return ("<" + Twine(tok::getTokenName(T.getKind())) + ">").str();
        return spelling(T).str();
      });
}

void TokenSequence::print(raw_ostream &OS, const ASTContext &C) const {
  print(OS, C, 0);
}

/// The text of \p T as display_string_of prints it; with
/// \p Marks, the mark of an entity or value token goes to \p Mark.
static std::string displayText(const Token &T, const ASTContext &C, bool Marks,
                               std::string &Mark) {
  std::string Text;
  llvm::raw_string_ostream TOS(Text);
  if (const ConstantExpr *CE = TokenSequence::getBoundValue(T)) {
    APValue V = CE->getAPValueResult();
    QualType Ty = CE->getType();
    if (Marks && (V.isInt() || V.isFloat() || V.isStruct() || V.isUnion() ||
                  V.isArray()))
      Mark = " /*value*/";
    if (V.isReflection() && V.getReflection().isValue()) {
      // A constant reflection as the call that makes it, so that the text
      // parses again.
      const ReflectedConstant *RC = V.getReflection().castAsConstant();
      TOS << "std::meta::reflect_constant(";
      printConstant(TOS, C, RC->getType(), RC->getValue());
      TOS << ')';
      if (Marks)
        Mark = " /*entity*/";
    } else if (V.isReflection()) {
      V.getReflection().print(TOS, C);
      if (Marks) {
        // The entity, without the ^^.
        if (StringRef(Text).starts_with("^^"))
          Text.erase(0, 2);
        Mark = " /*entity*/";
      }
    } else {
      printConstant(TOS, C, Ty, V);
    }
  } else if (const ParsedOperand *PO = TokenSequence::getParsedOperand(T);
             PO && PO->Element) {
    // An element token: its expression.
    TOS << PO->Text;
  } else if (T.isAnnotation()) {
    TOS << '<' << tok::getTokenName(T.getKind()) << '>';
  } else if (StringRef S = TokenSequence::spelling(T);
             !S.empty() || T.getLocation().isInvalid()) {
    TOS << S;
  } else {
    // A token whose kind does not give its spelling (tok::unknown: the
    // backslash of an interpolator of an enclosing literal): its text.
    const SourceManager &SM = C.getSourceManager();
    TOS << StringRef(SM.getCharacterData(SM.getSpellingLoc(T.getLocation())),
                     T.getLength());
  }
  return Text;
}

std::string TokenSequence::printToken(const Token &T, const ASTContext &C) {
  std::string Mark;
  return displayText(T, C, /*Marks=*/false, Mark);
}

void TokenSequence::print(raw_ostream &OS, const ASTContext &C,
                          unsigned Flags) const {
  bool Marks = Flags & PrintMarks;
  printTokens(OS, tokens(), /*SpaceAnnotations=*/false, Flags & PrintLines,
              [&](const Token &T, std::string &Mark) {
                return displayText(T, C, Marks, Mark);
              });
}
