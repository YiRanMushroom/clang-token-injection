//===- unittests/AST/TokenSequenceTest.cpp --- TokenSequence tests --------===//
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
#include "clang/AST/Reflection.h"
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
  // Numbers compare by type and value: '01' is the octal 1.
  EXPECT_TRUE(A1->isIdentical(*seq({ident("a"), punct(tok::plus), number("01")})));
  EXPECT_FALSE(A1->isIdentical(*seq({ident("a"), punct(tok::plus), number("1u")})));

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

TEST_F(TokenSequenceTest, NumericLiteralKey) {
  auto Key = TokenSequence::getNumericLiteralKey;
  EXPECT_EQ(Key("0x10"), Key("16"));
  EXPECT_EQ(Key("020"), Key("16"));
  EXPECT_EQ(Key("0b1'0000"), Key("16"));
  EXPECT_EQ(Key("007"), Key("7"));
  EXPECT_NE(Key("1"), Key("1u"));
  EXPECT_EQ(Key("1u"), Key("1U"));
  EXPECT_EQ(Key("1ull"), Key("1LLU"));
  EXPECT_NE(Key("1l"), Key("1ll"));
  EXPECT_EQ(Key("1.0"), Key("1.00"));
  EXPECT_EQ(Key("1e3"), Key("1000.0"));
  EXPECT_EQ(Key("0x1p4"), Key("16.0"));
  EXPECT_NE(Key("1.0"), Key("1.0f"));
  EXPECT_NE(Key("1"), Key("1.0"));
  EXPECT_EQ(Key("42_km"), Key("0x2a_km"));
  EXPECT_NE(Key("42_km"), Key("42_m"));
  EXPECT_EQ(Key("08"), "");   // not an octal number
  EXPECT_EQ(Key("0x"), "");
}

// Integer and floating literal tokens compare by the type [lex.icon] and
// [lex.fcon] give them on the target, and by their value.
TEST_F(TokenSequenceTest, NumbersByTargetType) {
  std::unique_ptr<ASTUnit> LP64 = tooling::buildASTFromCodeWithArgs(
      "", {"--target=x86_64-unknown-linux-gnu"}, "input.cpp");
  std::unique_ptr<ASTUnit> ILP32 = tooling::buildASTFromCodeWithArgs(
      "", {"--target=i686-unknown-linux-gnu"}, "input.cpp");
  ASSERT_TRUE(LP64 && ILP32);
  const ASTContext &L = LP64->getASTContext(), &I = ILP32->getASTContext();
  auto Equal = [&](const ASTContext &C, const char *A, const char *B) {
    bool E = TokenSequence::tokensEqual(C, number(A), number(B));
    // Sequences of their context compare and hash alike.
    const TokenSequence *SA = TokenSequence::create(C, {number(A)});
    const TokenSequence *SB = TokenSequence::create(C, {number(B)});
    EXPECT_EQ(SA->isIdentical(*SB), E) << A << " " << B;
    llvm::FoldingSetNodeID IA, IB;
    SA->Profile(IA);
    SB->Profile(IB);
    EXPECT_EQ(IA == IB, E) << A << " " << B;
    return E;
  };

  for (const ASTContext *C : {&L, &I}) {
    EXPECT_TRUE(Equal(*C, "16", "0x10"));
    EXPECT_TRUE(Equal(*C, "16", "0b1'0000"));
    EXPECT_TRUE(Equal(*C, "0xffffffff", "4294967295u")); // unsigned int
    EXPECT_FALSE(Equal(*C, "1", "1u"));
    EXPECT_FALSE(Equal(*C, "1", "1l")); // int, long
    EXPECT_TRUE(Equal(*C, "1.5", "15e-1"));
    EXPECT_FALSE(Equal(*C, "1.5", "1.5f"));
    EXPECT_FALSE(Equal(*C, "1", "1.0"));
  }
  // A decimal literal no int holds is long where long has 64 bits, long long
  // where it has 32.
  EXPECT_TRUE(Equal(L, "2147483648", "2147483648l"));
  EXPECT_FALSE(Equal(L, "2147483648", "2147483648ll"));
  EXPECT_TRUE(Equal(I, "2147483648", "2147483648l"));
  EXPECT_TRUE(Equal(I, "2147483648", "2147483648ll"));
  // A hexadecimal one may be unsigned int.
  for (const ASTContext *C : {&L, &I}) {
    EXPECT_TRUE(Equal(*C, "0x80000000", "2147483648u"));
    EXPECT_FALSE(Equal(*C, "0x80000000", "2147483648"));
  }
  // size_t is unsigned long on LP64, unsigned int on ILP32.
  EXPECT_TRUE(Equal(L, "42uz", "42ul"));
  EXPECT_FALSE(Equal(L, "42uz", "42u"));
  EXPECT_TRUE(Equal(I, "42uz", "42u"));
  EXPECT_FALSE(Equal(I, "42uz", "42ul"));
}

TEST_F(TokenSequenceTest, Classify) {
  EXPECT_EQ(TokenSequence::classify(ident("final")), TokenClass::Identifier);
  EXPECT_EQ(TokenSequence::classify(keyword("int")), TokenClass::Keyword);
  EXPECT_EQ(TokenSequence::classify(number("1")), TokenClass::Literal);
  EXPECT_EQ(TokenSequence::classify(punct(tok::spaceship)),
            TokenClass::Punctuator);
  int V;
  EXPECT_EQ(TokenSequence::classify(annot(&V)), TokenClass::Annotation);
  Token U;
  U.startToken();
  U.setKind(tok::unknown);
  EXPECT_EQ(TokenSequence::classify(U), TokenClass::Unknown);
}

TEST_F(TokenSequenceTest, BoundTokens) {
  QualType Int = ctx().IntTy;
  auto IntVal = [&](int N) {
    return APValue(llvm::APSInt(llvm::APInt(32, N), /*isUnsigned=*/false));
  };
  Token V16 = TokenSequence::makeBoundToken(ctx(), Int, IntVal(16), {});
  Token V16b = TokenSequence::makeBoundToken(ctx(), Int, IntVal(16), {});
  Token V17 = TokenSequence::makeBoundToken(ctx(), Int, IntVal(17), {});
  EXPECT_TRUE(TokenSequence::isValueToken(V16));
  EXPECT_FALSE(TokenSequence::isEntityToken(V16));
  EXPECT_TRUE(TokenSequence::tokensEqual(ctx(), V16, V16b));
  EXPECT_FALSE(TokenSequence::tokensEqual(ctx(), V16, V17));
  // A value token is not the literal it prints as.
  EXPECT_FALSE(TokenSequence::tokensEqual(ctx(), V16, number("16")));
  llvm::FoldingSetNodeID ID1, ID2;
  seq({V16})->Profile(ID1);
  seq({V16b})->Profile(ID2);
  EXPECT_EQ(ID1, ID2);

  Token E = TokenSequence::makeBoundToken(
      ctx(), ctx().MetaInfoTy,
      APValue(ReflectionValue::makeType(ctx().IntTy)), {});
  EXPECT_TRUE(TokenSequence::isEntityToken(E));

  std::string Out;
  llvm::raw_string_ostream OS(Out);
  seq({ident("f"), punct(tok::l_paren), V16, punct(tok::r_paren)})
      ->print(OS, ctx());
  EXPECT_EQ(Out, "f(16)");
}

} // namespace
