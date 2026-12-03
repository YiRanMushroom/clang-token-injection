//===- unittests/AST/TokenSequenceTest.cpp --- TokenSequence tests --------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "clang/AST/TokenSequence.h"
#include "clang/AST/ASTContext.h"
#include "clang/Frontend/ASTUnit.h"
#include "clang/Tooling/Tooling.h"
#include "llvm/ADT/FoldingSet.h"
#include "llvm/Support/raw_ostream.h"
#include "gtest/gtest.h"

using namespace clang;

namespace {

class TokenSequenceTest : public ::testing::Test {
protected:
  void SetUp() override {
    AST = tooling::buildASTFromCode("", "input.cpp");
    ASSERT_TRUE(AST);
  }

  ASTContext &ctx() { return AST->getASTContext(); }

  Token ident(StringRef Name, bool Space = false) {
    Token T;
    T.startToken();
    T.setKind(tok::identifier);
    T.setIdentifierInfo(&ctx().Idents.get(Name));
    T.setLength(Name.size());
    if (Space)
      T.setFlag(Token::LeadingSpace);
    return T;
  }

  Token keyword(StringRef Name, bool Space = false) {
    Token T = ident(Name, Space);
    T.setKind(T.getIdentifierInfo()->getTokenID());
    return T;
  }

  Token punct(tok::TokenKind K, bool Space = false) {
    Token T;
    T.startToken();
    T.setKind(K);
    T.setLength(strlen(tok::getPunctuatorSpelling(K)));
    if (Space)
      T.setFlag(Token::LeadingSpace);
    return T;
  }

  // Text must outlive the token (string literals in the tests do).
  Token number(const char *Text, bool Space = false) {
    Token T;
    T.startToken();
    T.setKind(tok::numeric_constant);
    T.setLiteralData(Text);
    T.setLength(strlen(Text));
    if (Space)
      T.setFlag(Token::LeadingSpace);
    return T;
  }

  Token annot(void *Value) {
    Token T;
    T.startToken();
    T.setKind(tok::annot_primary_expr);
    T.setAnnotationValue(Value);
    return T;
  }

  const TokenSequence *seq(ArrayRef<Token> Toks) {
    return TokenSequence::create(ctx(), Toks);
  }

  static std::string str(const TokenSequence *S) {
    std::string Out;
    llvm::raw_string_ostream OS(Out);
    S->print(OS);
    return Out;
  }

  std::unique_ptr<ASTUnit> AST;
};

TEST_F(TokenSequenceTest, CreateAndConcat) {
  const TokenSequence *E = TokenSequence::createEmpty(ctx());
  EXPECT_TRUE(E->empty());
  EXPECT_TRUE(E->tokens().empty());

  const TokenSequence *A = seq({ident("a"), punct(tok::plus, true)});
  const TokenSequence *B = seq({number("1", true)});
  EXPECT_EQ(A->size(), 2u);

  const TokenSequence *AB = TokenSequence::concat(ctx(), A, B);
  EXPECT_EQ(AB->size(), 3u);
  ASSERT_EQ(AB->tokens().size(), 3u);
  EXPECT_TRUE(AB->tokens()[1].is(tok::plus));
  EXPECT_TRUE(AB->tokens()[2].is(tok::numeric_constant));

  // Concatenating with the empty sequence gives the other operand.
  EXPECT_EQ(TokenSequence::concat(ctx(), A, E), A);
  EXPECT_EQ(TokenSequence::concat(ctx(), E, B), B);

  // The operands are unchanged (persistent).
  EXPECT_EQ(A->size(), 2u);
  EXPECT_EQ(B->size(), 1u);
}

TEST_F(TokenSequenceTest, AppendInALoop) {
  // s += t in a loop is amortized linear: the tokens move to a new buffer
  // only when the old one is full (capacity doubles).
  const unsigned N = 200000;
  Token T = ident("x", true);
  const TokenSequence *One = seq({T});
  const TokenSequence *S = TokenSequence::createEmpty(ctx());
  const Token *Data = nullptr;
  unsigned Moves = 0;
  for (unsigned I = 0; I != N; ++I) {
    S = TokenSequence::concat(ctx(), S, One);
    if (S->tokens().data() != Data) {
      Data = S->tokens().data();
      ++Moves;
    }
  }
  EXPECT_EQ(S->size(), N);
  EXPECT_LE(Moves, 20u);
  ArrayRef<Token> Toks = S->tokens();
  ASSERT_EQ(Toks.size(), N);
  EXPECT_EQ(Toks.front().getIdentifierInfo(), T.getIdentifierInfo());
  EXPECT_EQ(Toks.back().getIdentifierInfo(), T.getIdentifierInfo());

  // s += s.
  const TokenSequence *D = TokenSequence::concat(ctx(), S, S);
  EXPECT_EQ(D->size(), 2 * N);
  EXPECT_EQ(D->tokens()[2 * N - 1].getIdentifierInfo(), T.getIdentifierInfo());
}

TEST_F(TokenSequenceTest, Persistence) {
  // Earlier sequences on a shared buffer keep their tokens.
  const TokenSequence *A = seq({ident("a")});
  const TokenSequence *AB = TokenSequence::concat(ctx(), A, seq({ident("b", true)}));
  const TokenSequence *ABC = TokenSequence::concat(ctx(), AB, seq({ident("c", true)}));
  EXPECT_EQ(str(A), "a");
  EXPECT_EQ(str(AB), "a b");
  EXPECT_EQ(str(ABC), "a b c");
  // Appending to an older sequence (not the latest on its buffer) copies, so
  // the newer one is not overwritten.
  const TokenSequence *ABD = TokenSequence::concat(ctx(), AB, seq({ident("d", true)}));
  EXPECT_EQ(str(ABD), "a b d");
  EXPECT_EQ(str(ABC), "a b c");
  EXPECT_NE(ABD->tokens().data(), ABC->tokens().data());
  // Prepending works (it copies).
  const TokenSequence *XABC = TokenSequence::concat(ctx(), seq({ident("x")}), ABC);
  EXPECT_EQ(str(XABC), "x a b c");
  EXPECT_EQ(str(ABC), "a b c");
}

TEST_F(TokenSequenceTest, Equality) {
  const TokenSequence *A1 = seq({ident("a"), punct(tok::plus), number("1")});
  // Same tokens, other whitespace, built by concatenation.
  const TokenSequence *A2 = TokenSequence::concat(
      ctx(), seq({ident("a", true)}),
      seq({punct(tok::plus, true), number("1", true)}));
  EXPECT_TRUE(A1->isIdentical(*A2));
  EXPECT_TRUE(A2->isIdentical(*A1));

  llvm::FoldingSetNodeID ID1, ID2;
  A1->Profile(ID1);
  A2->Profile(ID2);
  EXPECT_EQ(ID1, ID2);

  // A different identifier, literal, kind, or length.
  EXPECT_FALSE(A1->isIdentical(*seq({ident("b"), punct(tok::plus), number("1")})));
  EXPECT_FALSE(A1->isIdentical(*seq({ident("a"), punct(tok::plus), number("2")})));
  EXPECT_FALSE(A1->isIdentical(*seq({ident("a"), punct(tok::minus), number("1")})));
  EXPECT_FALSE(A1->isIdentical(*seq({ident("a"), punct(tok::plus)})));
  // '1' and '01' are different spellings.
  EXPECT_FALSE(A1->isIdentical(*seq({ident("a"), punct(tok::plus), number("01")})));

  llvm::FoldingSetNodeID ID3;
  seq({ident("b"), punct(tok::plus), number("1")})->Profile(ID3);
  EXPECT_NE(ID1, ID3);

  // Annotation tokens compare by their value.
  int X, Y;
  EXPECT_TRUE(seq({annot(&X)})->isIdentical(*seq({annot(&X)})));
  EXPECT_FALSE(seq({annot(&X)})->isIdentical(*seq({annot(&Y)})));

  // Empty sequences are equal.
  EXPECT_TRUE(TokenSequence::createEmpty(ctx())->isIdentical(
      *TokenSequence::createEmpty(ctx())));
}

TEST_F(TokenSequenceTest, Print) {
  EXPECT_EQ(str(TokenSequence::createEmpty(ctx())), "");
  // Spaces where the source had them.
  EXPECT_EQ(str(seq({keyword("int"), ident("x", true), punct(tok::equal, true),
                     number("1", true), punct(tok::semi)})),
            "int x = 1;");
  // Where the text would lex differently without one.
  EXPECT_EQ(str(seq({keyword("int"), ident("x"), punct(tok::semi)})),
            "int x;");
  EXPECT_EQ(str(seq({ident("a"), punct(tok::plus), punct(tok::plus),
                     ident("b")})),
            "a+ +b");
  EXPECT_EQ(str(seq({ident("p"), punct(tok::minus), punct(tok::greater),
                     ident("q")})),
            "p- >q");
  EXPECT_EQ(str(seq({ident("a"), punct(tok::arrow), ident("b")})), "a->b");
  EXPECT_EQ(str(seq({ident("f"), punct(tok::l_paren), punct(tok::r_paren)})),
            "f()");
  EXPECT_EQ(str(seq({punct(tok::slash), punct(tok::star)})), "/ *");
  EXPECT_EQ(str(seq({number("1"), punct(tok::period), ident("x")})),
            "1 .x");
  int V;
  EXPECT_EQ(str(seq({ident("a"), annot(&V), ident("b")})),
            "a <annot_primary_expr> b");
}

} // namespace
