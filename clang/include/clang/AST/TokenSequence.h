//===--- TokenSequence.h - Token sequence values ----------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
/// \file
/// TokenSequence, the value behind a std::meta::token_sequence (token
/// injection, clang/docs/TokenInjection.rst): an immutable sequence of
/// clang::Token whose tokens are always one contiguous array.
///
/// A sequence is a view of a prefix of a buffer that is only ever appended
/// to. Appending to a sequence that views the whole used part of its buffer
/// writes past it, when there is room, and gives a view of the longer prefix;
/// every other view still sees exactly what it saw. Otherwise both operands
/// are copied into a new buffer with spare capacity. So building a sequence
/// with += in a loop is amortized linear, and a copy of a sequence never
/// copies tokens. (Prepending in a loop copies every time.) The design is
/// adapted from brevzin/llvm-project (see TokenSequence::concat).
///
/// Nodes and buffers are allocated in the ASTContext and live until the end
/// of the translation unit; they are never freed or reference counted, so an
/// APValue can hold a plain pointer to a node.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_TOKENSEQUENCE_H
#define LLVM_CLANG_AST_TOKENSEQUENCE_H

#include "clang/Basic/LLVM.h"
#include "clang/Lex/Token.h"
#include "llvm/ADT/ArrayRef.h"
#include <string>

namespace llvm {
class FoldingSetNodeID;
class raw_ostream;
} // namespace llvm

namespace clang {

class APValue;
class ASTContext;
class CallExpr;
class ConstantExpr;
class DeclContext;
class Expr;
class QualType;

/// The value of an annot_ti_parsed_operand token: an expression that exists
/// before the tokens that contain the token are parsed.
/// - A piece of the parse cache (T2-OPER-CACHE): an operand of a macro call
///   parsed before the macro ran, at a place in its expansion where its
///   tokens appear whole (TokenInjectionParser::prepareInjectedTokens).
/// - An element token (T2-OPER-TMPL-PACK, GCC cp_macro_element_token): an
///   operand of a macro call made at a substitution (an element of a pack,
///   an operand of a fold step), which exists only as an expression; the
///   macro receives it as one token (TokenSequence::makeElementToken).
struct ParsedOperand {
  /// The tokens of the piece as the macro saw them; for an element token,
  /// the token itself.
  ArrayRef<Token> Tokens;
  /// The parsed piece; null: parse the tokens again.
  Expr *E = nullptr;
  /// Where it was parsed: the context and whether it was unevaluated (a
  /// piece of the parse cache stands only in the same kind of place).
  DeclContext *Context = nullptr;
  bool Unevaluated = false;
  /// An element token: \c E stands wherever the token is parsed, at every
  /// occurrence.
  bool Element = false;
  /// What display_string_of shows for an element token.
  StringRef Text;
};

/// The classification of a token by std::meta::token_kind_of; the values are
/// those of std::meta::token_kind.
enum class TokenClass : unsigned {
  Identifier,
  Keyword,
  Literal,
  Punctuator,
  Annotation,
  Unknown,
};

class TokenSequence {
public:
  /// \name Bound tokens
  ///
  /// A bound token is what interpolating a constant makes: an
  /// annot_primary_expr token whose annotation value is a ConstantExpr
  /// holding the constant and its type. If the type is std::meta::info, it
  /// is an entity token (the entity the reflection represents); otherwise a
  /// value token. Two bound tokens are equal if their types and values are.
  ///@{

  /// A bound token for the constant \p V of type \p T at \p Loc.
  static Token makeBoundToken(const ASTContext &C, QualType T, const APValue &V,
                              SourceLocation Loc);
  /// The constant of the bound token \p Tok, or null if it is not one.
  static const ConstantExpr *getBoundValue(const Token &Tok);
  static bool isEntityToken(const Token &Tok);
  /// A bound token of a type other than std::meta::info, or a wire token.
  static bool isValueToken(const Token &Tok);

  /// A wire token (std::meta::wire_token, NAT-WIRE) is a value token of a
  /// wire type T: an annot_primary_expr token whose annotation value is the
  /// call std::meta::__wire_decode<T>(encoding) (<meta>, __meta/wire.h),
  /// the encoding a constant reflection. Where it is injected it is a fresh
  /// call of the same function (a prvalue of T); native code reads the
  /// encoding (token_value). \p Call is the call, as Sema built it.
  static Token makeWireToken(const Expr *Call, SourceLocation Loc);
  /// The call of the wire token \p Tok, or null if it is not one.
  static const CallExpr *getWireCall(const Token &Tok);
  /// The encoding argument of the call of a wire token (a constant of type
  /// std::meta::info), or null.
  static const ConstantExpr *getWireEncoding(const CallExpr *Call);
  ///@}

  /// \name Element tokens
  ///
  /// An element token (ParsedOperand::Element) stands for the expression
  /// \p E, an operand of a macro call made at a substitution. A sequence of
  /// element tokens is ordinary tokens for size, indexing, split_commas and
  /// interpolation; source_text_of fails for it (no source text);
  /// display_string_of shows \p Text. An element used several times is the
  /// same expression each time (GCC).
  ///@{
  static Token makeElementToken(const ASTContext &C, Expr *E, StringRef Text,
                                SourceLocation Loc);
  /// The value of the annot_ti_parsed_operand token \p Tok, or null if it is
  /// not one.
  static const ParsedOperand *getParsedOperand(const Token &Tok);
  ///@}

  /// The classification of \p Tok (std::meta::token_kind_of): alternative
  /// tokens (and, bitor, ...) are keywords; contextual keywords are
  /// identifiers; bound tokens are annotations; a token clang lexes as
  /// unknown (the backslash of an interpolator of a nested literal) is
  /// unknown.
  static TokenClass classify(const Token &Tok);

  /// The empty sequence (one per ASTContext is not needed: any empty node
  /// is equal to any other).
  static const TokenSequence *createEmpty(const ASTContext &C);

  /// A sequence holding a copy of \p Toks.
  static const TokenSequence *create(const ASTContext &C,
                                     ArrayRef<Token> Toks);

  /// The tokens of \p LHS followed by those of \p RHS. Amortized O(size of
  /// RHS) when LHS is the latest sequence built on its buffer; returns one
  /// of the operands when the other is empty.
  static const TokenSequence *concat(const ASTContext &C,
                                     const TokenSequence *LHS,
                                     const TokenSequence *RHS);

  unsigned size() const { return Size; }
  bool empty() const { return Size == 0; }

  /// The tokens, contiguous.
  ArrayRef<Token> tokens() const {
    return Buf ? ArrayRef<Token>(Buf->Data, Size) : ArrayRef<Token>();
  }

  /// Equality of token sequences: the same number of tokens and, in order,
  /// equal tokens. Tokens are equal if they have the same kind and value:
  /// identifiers and keywords by spelling (so an alternative token differs
  /// from its primary spelling), numbers by type and value (0x10 equals 16,
  /// 1 differs from 1u, 100000000000 equals 100000000000l where long is the
  /// type of both), other literals by spelling, bound tokens by type and
  /// value, other annotations by annotation value. Source locations and
  /// whitespace are ignored, as in the GCC implementation. Equal sequences
  /// need not share a node.
  bool isIdentical(const TokenSequence &Other) const;
  static bool tokensEqual(const ASTContext &C, const Token &A, const Token &B);

  /// Hashes what isIdentical compares.
  void Profile(llvm::FoldingSetNodeID &ID) const;

  /// Prints the spellings, with a space where the source had one and where
  /// two tokens would otherwise lex as one. Annotation tokens (bound
  /// elements) print as their annotation kind in angle brackets.
  void print(raw_ostream &OS) const;
  /// Likewise, but as the GCC implementation prints them
  /// (display_string_of): bound tokens as their constant (an entity token as
  /// ^^ and the entity, a value token as its value), integer and floating
  /// literals of a standard type by type and value (0x10 as 16, 1'000ull as
  /// 1000ull, 0.1 as 1.0000000000000001e-1, 1.f as 1.0e+0f), other literals
  /// by spelling.
  void print(raw_ostream &OS, const ASTContext &C) const;

  /// The text of the one token \p T in print(OS, C) (GCC print_token).
  static std::string printToken(const Token &T, const ASTContext &C);

  /// What print(OS, C, Flags) adds to the display_string_of form.
  enum PrintFlags : unsigned {
    /// Line breaks and indentation by blocks, as the GCC implementation's
    /// pretty_string_of and its dumps: a line ends after ';' (outside
    /// parentheses, brackets and braced lists), after the '}' of a block
    /// (unless ';', ',' or ')' follows) and after an access label; a block's
    /// contents are indented by two spaces. A '{' inside parentheses,
    /// brackets or a braced list, or after '=', ',', '(', '[' or 'return',
    /// opens a braced list, which stays on the line; an empty block is '{ }'.
    PrintLines = 1,
    /// An entity token as its entity followed by '/*entity*/', a value token
    /// of an arithmetic, enumeration or class type as its value followed by
    /// '/*value*/'.
    PrintMarks = 2,
  };
  /// print(OS, C) with the additions \p Flags (a mask of PrintFlags).
  void print(raw_ostream &OS, const ASTContext &C, unsigned Flags) const;

  /// A key identifying the value of the numeric literal spelled \p Spelling
  /// (digit separators, radix, the spelling of the suffix and of the
  /// exponent do not matter; the type the suffix gives does). Empty if
  /// \p Spelling is not a valid integer or floating literal.
  static std::string getNumericLiteralKey(StringRef Spelling);

  /// The value and type ([lex.icon], [lex.fcon]) of the integer or floating
  /// literal spelled \p Spelling; false for a user-defined literal, an
  /// extended floating type or an integer no standard type holds.
  static bool getNumericLiteralValue(const ASTContext &C, StringRef Spelling,
                                     QualType &Type, APValue &Value);

  /// The spelling of \p Tok without a SourceManager: identifiers and keywords
  /// by their IdentifierInfo, literals by their literal data, punctuators by
  /// their kind (a digraph prints as its primary spelling); empty for an
  /// annotation token.
  static StringRef spelling(const Token &Tok);

private:
  /// Storage shared by the sequences built on it; Used tokens are written,
  /// Capacity fit. Ctx: the context the tokens belong to (the target gives
  /// the types of numeric literals).
  struct Buffer {
    Token *Data;
    unsigned Used;
    unsigned Capacity;
    const ASTContext *Ctx;
  };

  TokenSequence(Buffer *Buf, unsigned Size) : Buf(Buf), Size(Size) {}

  /// A new buffer holding \p A then \p B, with room for \p Capacity tokens.
  static Buffer *makeBuffer(const ASTContext &C, ArrayRef<Token> A,
                            ArrayRef<Token> B, unsigned Capacity);

  Buffer *Buf;
  unsigned Size;
};

} // namespace clang

#endif // LLVM_CLANG_AST_TOKENSEQUENCE_H
