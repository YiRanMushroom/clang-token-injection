//===--- MetaTokenReflections.cpp - Token reflections ---------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Evaluation of __builtin_ti_token_reflection and
// __builtin_ti_token_reflection_query (-ftoken-reflections; the operations are
// documented in clang/include/clang/Basic/BuiltinsTokenInjection.td), the
// builtins behind the token reflection functions of <meta>
// (clang/lib/Headers/cxx/__meta/token-reflections.h). Errors are thrown as
// std::meta::exception with the what() texts of MetaContext::fail.
//
// The tokens come from the TokenRecorder (clang/AST/TokenRecorder.h): a part
// of a declaration is the range of recorded tokens between the locations of
// its first and last token, which the AST gives once the part is parsed, or
// which the parser recorded when it cached the part to parse it later. A
// specialization gives the tokens of the definition it is instantiated from,
// unsubstituted.
//
//===----------------------------------------------------------------------===//

#include "MetaEval.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/MetaSema.h"
#include "clang/AST/SemaProxy.h"
#include "clang/AST/StmtCXX.h"
#include "clang/AST/TokenRecorder.h"
#include "clang/AST/TokenSequence.h"
#include "clang/Basic/Builtins.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Lex/Lexer.h"
#include "llvm/ADT/STLExtras.h"

using namespace clang;
using namespace clang::meta;

namespace {

/// The %select of note_ti_tokrefl_not_kind.
enum class Expected : unsigned {
  Parameter,
  NonstaticDataMember,
  Function,
  Class,
  ClassDefinition,
  FunctionBody,
  DecoratedDeclaration,
  Initialized,
  MacroImplementation,
};
/// For code outside of this namespace (clang::Expected is visible there).
constexpr unsigned MacroImplementationKind =
    static_cast<unsigned>(Expected::MacroImplementation);

/// The %select of note_ti_tokrefl_not_written.
enum class Missing : unsigned {
  DefaultArgument,
  DefaultMemberInitializer,
  Body,
  Definition,
};

/// One entry of member_initializers_of.
struct MemInitEntry {
  ReflectionValue What;
  SmallVector<Token, 8> Tokens;
};

/// The token reflection queries of one builtin call.
class TokenReflections {
  MetaContext &Ctx;
  ASTContext &C;
  const TokenRecorder *Rec = nullptr;

public:
  explicit TokenReflections(MetaContext &Ctx)
      : Ctx(Ctx), C(Ctx.getASTContext()) {}

  /// Finds the recorder; fails the evaluation if there is none. The
  /// declarations of decorated entities (\p Decorated) need no
  /// -ftoken-reflections: the recorder of the translation unit.
  bool init(bool Decorated = false) {
    MetaSema *MS = Ctx.requireMetaSema();
    if (!MS)
      return false;
    Rec = Decorated ? MS->getTranslationUnitTokens() : MS->getTokenRecorder();
    if (!Rec) {
      Ctx.failHard(diag::note_meta_requires_sema) << Ctx.getBuiltinName();
      return false;
    }
    return true;
  }

  bool failKind(Expected E) {
    Ctx.fail(diag::note_ti_tokrefl_not_kind) << static_cast<unsigned>(E);
    return false;
  }
  bool failMissing(Missing M) {
    Ctx.fail(diag::note_ti_tokrefl_not_written) << static_cast<unsigned>(M);
    return false;
  }

  /// \name Ranges
  ///@{

  /// The index of the recorded token at \p Loc. The end of an AST node can
  /// be the second half of a split '>>', whose location is not that of a
  /// recorded token: the token containing it is meant.
  std::optional<unsigned> indexOf(SourceLocation Loc) const {
    if (Loc.isInvalid())
      return std::nullopt;
    if (std::optional<unsigned> I = Rec->find(Loc))
      return I;
    const SourceManager &SM = C.getSourceManager();
    SourceLocation Begin =
        Loc.isMacroID() ? SM.getImmediateExpansionRange(Loc).getBegin()
                        : Lexer::GetBeginningOfToken(Loc, SM, C.getLangOpts());
    if (Begin == Loc)
      return std::nullopt;
    return Rec->find(Begin);
  }

  /// The recorded tokens from the token at \p First to the one at \p Last;
  /// empty if they are not recorded or not in this order.
  ArrayRef<Token> tokensBetween(SourceLocation First,
                                SourceLocation Last) const {
    std::optional<unsigned> F = indexOf(First), L = indexOf(Last);
    if (!F || !L || *F > *L)
      return {};
    return Rec->tokens({*F, *L});
  }

  /// tokensBetween, if the tokens are bracketed by \p Open and \p Close
  /// (which keeps the locations of implicit nodes from being taken as
  /// tokens).
  ArrayRef<Token> bracketed(SourceLocation First, SourceLocation Last,
                            tok::TokenKind Open, tok::TokenKind Close) const {
    ArrayRef<Token> T = tokensBetween(First, Last);
    if (T.size() < 2 || !T.front().is(Open) || !T.back().is(Close))
      return {};
    return T;
  }
  ///@}

  /// \name Patterns: what a specialization is instantiated from
  ///@{

  /// The function whose written definition gives the tokens of \p FD: the
  /// pattern of an instantiated specialization or member, the templated
  /// declaration of the member template a member template of a class
  /// template specialization is instantiated from, else \p FD.
  static const FunctionDecl *functionPattern(const FunctionDecl *FD) {
    if (const FunctionDecl *P =
            FD->getTemplateInstantiationPattern(/*ForDefinition=*/true))
      return P;
    if (FunctionTemplateDecl *FTD = FD->getDescribedFunctionTemplate()) {
      while (FunctionTemplateDecl *From =
                 FTD->getInstantiatedFromMemberTemplate()) {
        if (FTD->isMemberSpecialization())
          break;
        FTD = From;
      }
      return FTD->getTemplatedDecl();
    }
    return FD;
  }

  /// The class whose written definition gives the tokens of \p RD: its own,
  /// the selected partial specialization or the primary template for a
  /// specialization, the pattern of a member class (template) of a class
  /// template specialization.
  static const CXXRecordDecl *classPattern(const CXXRecordDecl *RD) {
    if (ClassTemplateDecl *CTD = RD->getDescribedClassTemplate()) {
      while (ClassTemplateDecl *From =
                 CTD->getInstantiatedFromMemberTemplate()) {
        if (CTD->isMemberSpecialization())
          break;
        CTD = From;
      }
      return CTD->getTemplatedDecl();
    }
    if (const CXXRecordDecl *P = RD->getTemplateInstantiationPattern())
      return P;
    return RD;
  }

  /// The field of the pattern of \p FD's class that \p FD is instantiated
  /// from, or null.
  const FieldDecl *fieldPattern(const FieldDecl *FD) const {
    const auto *RD = dyn_cast<CXXRecordDecl>(FD->getParent());
    const CXXRecordDecl *Pattern =
        RD ? RD->getTemplateInstantiationPattern() : nullptr;
    if (!Pattern || Pattern == RD)
      return nullptr;
    if (!FD->getDeclName())
      return C.getInstantiatedFromUnnamedFieldDecl(const_cast<FieldDecl *>(FD));
    for (const NamedDecl *ND : Pattern->lookup(FD->getDeclName()))
      if (const auto *PF = dyn_cast<FieldDecl>(ND))
        return PF;
    return nullptr;
  }
  ///@}

  /// \name The parts
  ///@{

  /// The tokens of the default argument of \p PVD written in any declaration
  /// of its function (or of the function it is instantiated from).
  ArrayRef<Token> defaultArgument(const ParmVarDecl *PVD) const {
    const auto *FD = dyn_cast<FunctionDecl>(PVD->getDeclContext());
    if (!FD)
      return {};
    unsigned Index = PVD->getFunctionScopeIndex();
    for (const FunctionDecl *R : functionPattern(FD)->redecls())
      if (Index < R->getNumParams())
        if (std::optional<TokenRecorder::Range> Range = Rec->getPart(
                TokenRecorder::Part::DefaultArgument, R->getParamDecl(Index)))
          return Rec->tokens(*Range);
    return {};
  }

  /// \p Part preceded by the '=' before it in the recorded tokens, if there
  /// is one: the '=' of a default argument or default member initializer.
  ArrayRef<Token> withEqual(ArrayRef<Token> Part) const {
    if (Part.empty())
      return Part;
    ArrayRef<Token> All = Rec->tokens();
    size_t First = Part.data() - All.data();
    if (First == 0 || All[First - 1].isNot(tok::equal))
      return Part;
    return All.slice(First - 1, Part.size() + 1);
  }

  /// The initializer of the variable \p VD as written in any declaration of
  /// it (or of what it is instantiated from); empty if none is recorded.
  ArrayRef<Token> variableInitializer(const VarDecl *VD) const {
    const VarDecl *Pattern = VD->getTemplateInstantiationPattern();
    for (const VarDecl *V : {VD, Pattern}) {
      if (!V)
        continue;
      for (const VarDecl *R : V->redecls())
        if (std::optional<TokenRecorder::Range> Range =
                Rec->getPart(TokenRecorder::Part::Initializer, R))
          return Rec->tokens(*Range);
    }
    return {};
  }

  /// initializer_tokens_of of the variable, data member or parameter \p D as
  /// written: '= e' with the '=', '{ ... }', '( ... )'.
  ArrayRef<Token> writtenInitializer(const Decl *D) const {
    if (const auto *PVD = dyn_cast<ParmVarDecl>(D))
      return withEqual(defaultArgument(PVD));
    if (const auto *FD = dyn_cast<FieldDecl>(D))
      return withEqual(defaultMemberInitializer(FD));
    return variableInitializer(cast<VarDecl>(D));
  }

  /// The tokens of the default member initializer of \p FD.
  ArrayRef<Token> defaultMemberInitializer(const FieldDecl *FD) const {
    for (; FD; FD = fieldPattern(FD))
      if (std::optional<TokenRecorder::Range> Range =
              Rec->getPart(TokenRecorder::Part::DefaultMemberInitializer, FD))
        return Rec->tokens(*Range);
    return {};
  }

  /// The function-body as written of the definition of \p FD (or of what it
  /// is instantiated from): from 'try', the ':' of the ctor-initializer or
  /// the '{' to the last '}'. Empty if it has none written in this
  /// translation unit (declared only, defaulted, deleted, implicit).
  ArrayRef<Token> functionBody(const FunctionDecl *FD) const {
    for (const FunctionDecl *R : functionPattern(FD)->redecls()) {
      if (R->isDefaulted() || R->isDeleted() || R->isImplicit())
        continue;
      // Cached in its class and perhaps not parsed yet.
      if (std::optional<TokenRecorder::Range> Range =
              Rec->getPart(TokenRecorder::Part::FunctionBody, R))
        return Rec->tokens(*Range);
      if (!R->doesThisDeclarationHaveABody())
        continue;
      const Stmt *Body = R->getBody();
      if (const auto *CS = dyn_cast_or_null<CompoundStmt>(Body))
        return bracketed(CS->getLBracLoc(), CS->getRBracLoc(), tok::l_brace,
                         tok::r_brace);
      if (const auto *TS = dyn_cast_or_null<CXXTryStmt>(Body)) {
        ArrayRef<Token> T = tokensBetween(TS->getTryLoc(), TS->getEndLoc());
        if (T.size() >= 2 && T.front().is(tok::kw_try) &&
            T.back().is(tok::r_brace))
          return T;
      }
      return {};
    }
    return {};
  }

  /// body_tokens_of: the function-body \p FB without its ctor-initializer.
  /// The compound-statement is found from the end, by matching brackets
  /// (the tokens of a function-body are balanced): it is the last block
  /// that is not a handler.
  static void bodyTokens(ArrayRef<Token> FB, SmallVectorImpl<Token> &Out) {
    if (FB.front().is(tok::l_brace)) {
      Out.append(FB.begin(), FB.end());
      return;
    }
    size_t Close = FB.size() - 1;
    size_t Open = matchBackward(FB, Close);
    // Skip the handlers 'catch ( ... ) { ... }' of a function-try-block.
    while (Open >= 2 && FB[Open - 1].is(tok::r_paren)) {
      size_t LParen = matchBackward(FB, Open - 1);
      if (LParen == 0 || !FB[LParen - 1].is(tok::kw_catch) || LParen < 2)
        break;
      Close = LParen - 2;
      Open = matchBackward(FB, Close);
    }
    if (FB.front().is(tok::kw_try))
      Out.push_back(FB.front());
    Out.append(FB.begin() + Open, FB.end());
  }

  /// The index of the bracket opening the one that closes at \p Close.
  static size_t matchBackward(ArrayRef<Token> T, size_t Close) {
    unsigned Depth = 0;
    for (size_t I = Close + 1; I-- != 0;) {
      if (T[I].isOneOf(tok::r_brace, tok::r_paren, tok::r_square))
        ++Depth;
      else if (T[I].isOneOf(tok::l_brace, tok::l_paren, tok::l_square) &&
               --Depth == 0)
        return I;
    }
    return 0;
  }

  /// The written definition that \p RD's tokens come from, or null.
  const CXXRecordDecl *classDefinition(const CXXRecordDecl *RD) const {
    const CXXRecordDecl *Def = classPattern(RD)->getDefinition();
    if (!Def || Def->isBeingDefined() || Def->isLambda())
      return nullptr;
    return Def;
  }

  /// The tokens of the definition \p Def from its '{' to its '}'.
  ArrayRef<Token> classBody(const CXXRecordDecl *Def) const {
    SourceRange Braces = Def->getBraceRange();
    return bracketed(Braces.getBegin(), Braces.getEnd(), tok::l_brace,
                     tok::r_brace);
  }

  /// The tokens of the base-clause of \p Def, without the ':'.
  ArrayRef<Token> baseClause(const CXXRecordDecl *Def) const {
    if (Def->getNumBases() == 0)
      return {};
    const CXXBaseSpecifier &Last = *(Def->bases_end() - 1);
    return tokensBetween(Def->bases_begin()->getBeginLoc(),
                         Last.isPackExpansion() ? Last.getEllipsisLoc()
                                                : Last.getEndLoc());
  }

  /// The tokens of the declaration of the decorated entity \p R as written
  /// after its decorators; empty if \p R is not a decorated entity.
  ArrayRef<Token> declaration(ReflectionValue R) const {
    // The key of TokenRecorder::Part::Declaration: the canonical declaration
    // of the entity, of the templated declaration of a template.
    const Decl *D = nullptr;
    if (R.isType()) {
      QualType T = R.castAsType();
      if (const auto *TT = dyn_cast<TypedefType>(T.getTypePtr()))
        D = TT->getDecl();
      else
        D = T->getAsTagDecl();
    } else if (R.isTemplate()) {
      if (const TemplateDecl *TD = R.castAsTemplate().getAsTemplateDecl())
        D = TD->getTemplatedDecl();
    } else if (R.isDeclaration()) {
      D = R.castAsDeclaration();
    }
    if (!D)
      return {};
    if (std::optional<TokenRecorder::Range> Range = Rec->getPart(
            TokenRecorder::Part::Declaration, D->getCanonicalDecl()))
      return Rec->tokens(*Range);
    return {};
  }

  /// The entries of member_initializers_of for the body of \p FD.
  bool memberInitializers(const FunctionDecl *FD,
                          SmallVectorImpl<MemInitEntry> &Out);

  /// The entry, or for a pack expansion the entries, of the written
  /// mem-initializer \p I of \p Def, the definition the tokens come from of
  /// a constructor of \p Cls.
  void addMemberInitializer(const CXXCtorInitializer *I,
                            const CXXConstructorDecl *Def,
                            const CXXRecordDecl *Cls,
                            SmallVectorImpl<MemInitEntry> &Out);
  ///@}

  /// \name The operations
  ///@{
  bool evaluate(int64_t Op, ArrayRef<MetaArg> Args, APValue &Result);
  bool query(int64_t Op, ReflectionValue R, APValue &Result);
  ///@}

private:
  /// \name Operations of evaluate
  ///@{
  bool bodyTokensOf(ReflectionValue R, APValue &Result);
  /// Entry \p I of member_initializers_of: what it initializes (operation
  /// 4) or its tokens (5).
  bool memberInitializerOf(int64_t Op, ReflectionValue R, uint64_t I,
                           APValue &Result);
  bool classDefinitionOf(ReflectionValue R, APValue &Result);
  /// member_specification_tokens_of (operation 7), base_clause_tokens_of (8).
  bool classTokensOf(int64_t Op, ReflectionValue R, APValue &Result);
  ///@}

  bool makeSequence(ArrayRef<Token> Toks, APValue &Result) const {
    Result = APValue(
        ReflectionValue::makeTokenSequence(TokenSequence::create(C, Toks)));
    return true;
  }

  /// The body std::meta::set_body gave to \p FD (empty for none): it is the
  /// body of \p FD from then on.
  ArrayRef<Token> setBodyOf(const FunctionDecl *FD) const {
    if (MetaSema *MS = Ctx.getMetaSema())
      if (const TokenSequence *B = MS->getSetBody(FD))
        return B->tokens();
    return {};
  }

  /// The initializer std::meta::set_initializer gave to \p D (an empty
  /// sequence: removed), or null.
  const TokenSequence *setInitializerOf(const Decl *D) const {
    if (MetaSema *MS = Ctx.getMetaSema())
      return MS->getSetInitializer(D);
    return nullptr;
  }

  /// A default argument or default member initializer given by
  /// set_initializer, without its '=' (as default_argument_of and
  /// default_initializer_of give it); null if none was given.
  std::optional<ArrayRef<Token>> setDefaultOf(const Decl *D) const {
    const TokenSequence *S = setInitializerOf(D);
    if (!S)
      return std::nullopt;
    ArrayRef<Token> T = S->tokens();
    if (!T.empty() && T.front().is(tok::equal))
      T = T.drop_front();
    return T;
  }

  /// The variable, data member or parameter \p R reflects (the templated
  /// declaration of a variable template), or null.
  static const Decl *getInitialized(ReflectionValue R) {
    const Decl *D = nullptr;
    if (R.isParameter())
      D = R.castAsParameter();
    else if (R.isDeclaration())
      D = R.castAsDeclaration();
    else if (R.isTemplate())
      if (const auto *VTD = dyn_cast_or_null<VarTemplateDecl>(
              R.castAsTemplate().getAsTemplateDecl()))
        D = VTD->getTemplatedDecl();
    return isa_and_nonnull<VarDecl, FieldDecl>(D) ? D : nullptr;
  }

  /// The function \p R reflects (the templated declaration of a function
  /// template), or null.
  static const FunctionDecl *getFunction(ReflectionValue R) {
    if (R.isDeclaration())
      return dyn_cast<FunctionDecl>(R.castAsDeclaration());
    if (R.isTemplate())
      if (const auto *FTD = dyn_cast_or_null<FunctionTemplateDecl>(
              R.castAsTemplate().getAsTemplateDecl()))
        return FTD->getTemplatedDecl();
    return nullptr;
  }

  /// The class \p R reflects (through aliases; the pattern of a class
  /// template), or null.
  static const CXXRecordDecl *getClass(ReflectionValue R) {
    if (R.isType())
      return R.castAsType().getCanonicalType()->getAsCXXRecordDecl();
    if (R.isTemplate())
      if (const auto *CTD = dyn_cast_or_null<ClassTemplateDecl>(
              R.castAsTemplate().getAsTemplateDecl()))
        return CTD->getTemplatedDecl();
    return nullptr;
  }

  /// The function of the function-body reflection \p R.
  static const FunctionDecl *getBodyFunction(ReflectionValue R) {
    const Decl *D = R.castAsFunctionBody();
    if (const auto *FTD = dyn_cast<FunctionTemplateDecl>(D))
      return FTD->getTemplatedDecl();
    return cast<FunctionDecl>(D);
  }
};

} // namespace

/// Whether the mem-initializer \p I of a constructor of \p Cls names \p Cls
/// itself: a delegation. In a template Sema keeps it as an initializer of a
/// dependent base (the injected-class-name or the template-id of the class).
static bool isDelegation(const ASTContext &C, const CXXCtorInitializer *I,
                         const CXXRecordDecl *Cls) {
  if (I->isDelegatingInitializer())
    return true;
  if (!I->isBaseInitializer())
    return false;
  QualType T = I->getTypeSourceInfo()->getType();
  if (declaresSameEntity(Cls, T->getAsCXXRecordDecl()))
    return true;
  if (const ClassTemplateDecl *CTD = Cls->getDescribedClassTemplate())
    return C.hasSameUnqualifiedType(
        T, CTD->getCanonicalInjectedSpecializationType(C));
  if (const auto *PS = dyn_cast<ClassTemplatePartialSpecializationDecl>(Cls))
    return C.hasSameUnqualifiedType(
        T, PS->getCanonicalInjectedSpecializationType(C));
  return false;
}

/// The mem-initializers of the constructor definition \p Def as written, in
/// source order.
static SmallVector<const CXXCtorInitializer *, 8>
writtenInitializers(const CXXConstructorDecl *Def) {
  SmallVector<const CXXCtorInitializer *, 8> Inits;
  for (const CXXCtorInitializer *I : Def->inits())
    if (I->isWritten())
      Inits.push_back(I);
  llvm::stable_sort(
      Inits, [](const CXXCtorInitializer *A, const CXXCtorInitializer *B) {
        return A->getSourceOrder() < B->getSourceOrder();
      });
  return Inits;
}

bool TokenReflections::memberInitializers(const FunctionDecl *FD,
                                          SmallVectorImpl<MemInitEntry> &Out) {
  const auto *Ctor = dyn_cast<CXXConstructorDecl>(FD);
  if (!Ctor)
    return true;
  // The definition the tokens come from.
  const FunctionDecl *Def = nullptr;
  if (!functionPattern(Ctor)->isDefined(Def))
    return true;
  // What is initialized belongs to the class of the constructor asked (a
  // specialization, while the tokens are its pattern's).
  for (const CXXCtorInitializer *I :
       writtenInitializers(cast<CXXConstructorDecl>(Def)))
    addMemberInitializer(I, cast<CXXConstructorDecl>(Def), Ctor->getParent(),
                         Out);
  return true;
}

void TokenReflections::addMemberInitializer(
    const CXXCtorInitializer *I, const CXXConstructorDecl *Def,
    const CXXRecordDecl *Cls, SmallVectorImpl<MemInitEntry> &Out) {
  MemInitEntry E;
  ArrayRef<Token> Toks = tokensBetween(I->getLParenLoc(), I->getRParenLoc());
  E.Tokens.append(Toks.begin(), Toks.end());

  if (isDelegation(C, I, Def->getParent())) {
    // A delegating initializer initializes the class itself.
    E.What = ReflectionValue::makeType(C.getCanonicalTagType(Cls));
    Out.push_back(std::move(E));
    return;
  }

  const NamedDecl *Member = nullptr;
  if (I->isMemberInitializer())
    Member = I->getMember();
  else if (I->isIndirectMemberInitializer())
    Member = I->getIndirectMember();
  if (Member) {
    // A member of the pattern: the member of the constructor's class.
    if (Member->getDeclContext() != Cls && Member->getDeclName())
      for (const NamedDecl *ND : Cls->lookup(Member->getDeclName()))
        if (isa<FieldDecl, IndirectFieldDecl>(ND)) {
          Member = ND;
          break;
        }
    E.What = makeDeclReflection(C, Member);
    Out.push_back(std::move(E));
    return;
  }

  // A base class: a dependent type (a pack expansion) is resolved with the
  // template arguments of the constructor's class.
  QualType Base = I->getTypeSourceInfo()->getType();
  if (!Base->isDependentType() && !I->isPackExpansion()) {
    E.What = ReflectionValue::makeType(Base.getCanonicalType());
    Out.push_back(std::move(E));
    return;
  }
  if (Cls->isDependentContext()) {
    // The pattern itself: nothing to substitute; the whole mem-initializer.
    E.Tokens.clear();
    ArrayRef<Token> Whole = tokensBetween(
        I->getSourceRange().getBegin(),
        I->isPackExpansion() ? I->getEllipsisLoc() : I->getRParenLoc());
    E.Tokens.append(Whole.begin(), Whole.end());
    Out.push_back(std::move(E));
    return;
  }
  SmallVector<QualType, 4> Types;
  MetaSema *MS = Ctx.getMetaSema();
  if (!MS || !MS->substituteIntoSpecialization(Base, Cls, I->isPackExpansion(),
                                               Ctx.getLoc(), Types)) {
    Out.push_back(std::move(E));
    return;
  }
  for (QualType T : Types) {
    MemInitEntry Each;
    Each.What = ReflectionValue::makeType(T.getCanonicalType());
    Each.Tokens = E.Tokens;
    Out.push_back(std::move(Each));
  }
}

bool TokenReflections::bodyTokensOf(ReflectionValue R, APValue &Result) {
  if (!R.isFunctionBody())
    return failKind(Expected::FunctionBody);
  ArrayRef<Token> FB = setBodyOf(getBodyFunction(R));
  if (FB.empty())
    FB = functionBody(getBodyFunction(R));
  if (FB.empty())
    return failMissing(Missing::Body);
  SmallVector<Token, 64> Toks;
  bodyTokens(FB, Toks);
  return makeSequence(Toks, Result);
}

bool TokenReflections::memberInitializerOf(int64_t Op, ReflectionValue R,
                                           uint64_t I, APValue &Result) {
  if (!R.isFunctionBody())
    return failKind(Expected::FunctionBody);
  SmallVector<MemInitEntry, 8> Entries;
  if (!memberInitializers(getBodyFunction(R), Entries))
    return false;
  if (I >= Entries.size()) {
    Ctx.failHard(diag::note_ti_bad_token_operation)
        << Ctx.getBuiltinName() << std::to_string(Op);
    return false;
  }
  if (Op == 4) {
    Result = APValue(Entries[I].What);
    return true;
  }
  return makeSequence(Entries[I].Tokens, Result);
}

bool TokenReflections::classDefinitionOf(ReflectionValue R, APValue &Result) {
  const CXXRecordDecl *RD = getClass(R);
  if (!RD)
    return failKind(Expected::Class);
  // The definition of a specialization is that of the partial
  // specialization its instantiation selects: instantiate it first.
  if (!RD->isDependentContext() && !RD->isLambda())
    if (MetaSema *MS = Ctx.getMetaSema())
      (void)MS->requireCompleteType(Ctx.getLoc(), C.getCanonicalTagType(RD));
  const CXXRecordDecl *Def = classDefinition(RD);
  if (!Def || classBody(Def).empty())
    return failMissing(Missing::Definition);
  Result = APValue(ReflectionValue::makeClassDefinition(RD));
  return true;
}

bool TokenReflections::classTokensOf(int64_t Op, ReflectionValue R,
                                     APValue &Result) {
  if (!R.isClassDefinition())
    return failKind(Expected::ClassDefinition);
  const CXXRecordDecl *Def = classDefinition(R.castAsClassDefinition());
  ArrayRef<Token> Body = Def ? classBody(Def) : ArrayRef<Token>();
  if (Body.empty())
    return failMissing(Missing::Definition);
  return makeSequence(Op == 7 ? Body.drop_front().drop_back() : baseClause(Def),
                      Result);
}

bool TokenReflections::evaluate(int64_t Op, ArrayRef<MetaArg> Args,
                                APValue &Result) {
  ReflectionValue R = Args[1].getReflection();
  switch (Op) {
  case 0: { // default_argument_of
    if (!R.isParameter())
      return failKind(Expected::Parameter);
    std::optional<ArrayRef<Token>> Set = setDefaultOf(R.castAsParameter());
    ArrayRef<Token> T = Set ? *Set : defaultArgument(R.castAsParameter());
    if (T.empty())
      return failMissing(Missing::DefaultArgument);
    return makeSequence(T, Result);
  }
  case 1: { // default_initializer_of
    const auto *FD = R.isDeclaration()
                         ? dyn_cast<FieldDecl>(R.castAsDeclaration())
                         : nullptr;
    if (!FD)
      return failKind(Expected::NonstaticDataMember);
    std::optional<ArrayRef<Token>> Set = setDefaultOf(FD);
    ArrayRef<Token> T = Set ? *Set : defaultMemberInitializer(FD);
    if (T.empty())
      return failMissing(Missing::DefaultMemberInitializer);
    return makeSequence(T, Result);
  }
  case 2: { // function_body_of
    const FunctionDecl *FD = getFunction(R);
    if (!FD)
      return failKind(Expected::Function);
    if (setBodyOf(FD).empty() && functionBody(FD).empty())
      return failMissing(Missing::Body);
    Result = APValue(ReflectionValue::makeFunctionBody(FD));
    return true;
  }
  case 3: // body_tokens_of
    return bodyTokensOf(R, Result);
  case 4:
  case 5: // member_initializers_of: entry I
    return memberInitializerOf(Op, R, Args[2].getInt().getZExtValue(), Result);
  case 6: // class_definition_of
    return classDefinitionOf(R, Result);
  case 7: // member_specification_tokens_of
  case 8: // base_clause_tokens_of
    return classTokensOf(Op, R, Result);
  case 9: { // declaration_tokens_of
    ArrayRef<Token> T = declaration(R);
    if (T.empty())
      return failKind(Expected::DecoratedDeclaration);
    return makeSequence(T, Result);
  }
  case 10: { // initializer_tokens_of
    const Decl *D = getInitialized(R);
    if (!D)
      return failKind(Expected::Initialized);
    if (const TokenSequence *S = setInitializerOf(D))
      return makeSequence(S->tokens(), Result);
    return makeSequence(writtenInitializer(D), Result);
  }
  default:
    Ctx.failHard(diag::note_ti_bad_token_operation)
        << Ctx.getBuiltinName() << std::to_string(Op);
    return false;
  }
}

bool TokenReflections::query(int64_t Op, ReflectionValue R, APValue &Result) {
  switch (Op) {
  case 0: // is_function_body
    Result = Ctx.makeInt(R.isFunctionBody());
    return true;
  case 1: // is_class_definition
    Result = Ctx.makeInt(R.isClassDefinition());
    return true;
  case 2: { // class_key_of: 0 class, 1 struct, 2 union
    if (!R.isClassDefinition())
      return failKind(Expected::ClassDefinition);
    const CXXRecordDecl *Def = classDefinition(R.castAsClassDefinition());
    if (!Def || classBody(Def).empty())
      return failMissing(Missing::Definition);
    Result = Ctx.makeInt(Def->isUnion() ? 2 : Def->isClass() ? 0 : 1);
    return true;
  }
  case 3: { // member_initializers_of: the number of entries
    if (!R.isFunctionBody())
      return failKind(Expected::FunctionBody);
    SmallVector<MemInitEntry, 8> Entries;
    if (!memberInitializers(getBodyFunction(R), Entries))
      return false;
    Result = Ctx.makeInt(Entries.size());
    return true;
  }
  default:
    Ctx.failHard(diag::note_ti_bad_token_operation)
        << Ctx.getBuiltinName() << std::to_string(Op);
    return false;
  }
}

/// Whether \p T is std::meta::token_sequence, cv-qualified or a reference.
static bool isTokenSequence(QualType T) {
  const auto *RD = T.getNonReferenceType()->getAsCXXRecordDecl();
  if (!RD || !RD->getIdentifier() || RD->getName() != "token_sequence")
    return false;
  const auto *Meta = dyn_cast<NamespaceDecl>(RD->getDeclContext());
  return Meta && Meta->getIdentifier() && Meta->getName() == "meta" &&
         Meta->getParent()->isStdNamespace();
}

/// The implementation a macro declaration of std::meta::macro names: a
/// consteval function, or function template, named by an identifier, not a
/// non-static member function, that takes two token sequences and returns
/// one. Sets \p FTD for a function template; null if \p R is not one.
static const FunctionDecl *
macroImplementation(ReflectionValue R, const FunctionTemplateDecl *&FTD) {
  const FunctionDecl *FD = nullptr;
  FTD = nullptr;
  if (R.isDeclaration())
    FD = dyn_cast<FunctionDecl>(R.castAsDeclaration());
  else if (R.isTemplate())
    if ((FTD = dyn_cast_or_null<FunctionTemplateDecl>(
             R.castAsTemplate().getAsTemplateDecl())))
      FD = FTD->getTemplatedDecl();
  const auto *MD = dyn_cast_or_null<CXXMethodDecl>(FD);
  if (!FD || !FD->getIdentifier() || !FD->isConsteval() ||
      FD->getNumParams() != 2 || (MD && !MD->isStatic()) ||
      !isTokenSequence(FD->getReturnType()) ||
      !isTokenSequence(FD->getParamDecl(0)->getType()) ||
      !isTokenSequence(FD->getParamDecl(1)->getType()))
    return nullptr;
  return FD;
}

/// For a macro template implemented by \p FTD: its template head as written
/// (\p Head, with a space after it) and the template arguments that name the
/// implementation (appended to \p Impl, <T, U...>). False if a template
/// parameter is unnamed or the head has no source text.
static bool macroTemplateParts(const ASTContext &C,
                               const FunctionTemplateDecl *FTD,
                               std::string &Head, std::string &Impl) {
  const TemplateParameterList *TPL = FTD->getTemplateParameters();
  StringRef Written = Lexer::getSourceText(
      CharSourceRange::getTokenRange(TPL->getSourceRange()),
      C.getSourceManager(), C.getLangOpts());
  if (Written.empty())
    return false;
  Head = Written.str() + " ";
  Impl += "<";
  for (unsigned I = 0, N = TPL->size(); I != N; ++I) {
    const NamedDecl *P = TPL->getParam(I);
    if (!P->getIdentifier())
      return false;
    Impl += (I ? ", " : "") + P->getName().str();
    if (P->isParameterPack())
      Impl += "...";
  }
  Impl += ">";
  return true;
}

/// 11 (r, f): the macro declarations of std::meta::macro, made as text and
/// lexed at the call.
static bool macroDeclaration(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                             APValue &Result) {
  ASTContext &C = Ctx.getASTContext();
  int64_t Form = Args[2].getInt().getSExtValue();
  const FunctionTemplateDecl *FTD = nullptr;
  const FunctionDecl *FD = macroImplementation(Args[1].getReflection(), FTD);
  std::string Head, Impl = FD ? FD->getName().str() : "";
  if (!FD || (FTD && !macroTemplateParts(C, FTD, Head, Impl))) {
    Ctx.fail(diag::note_ti_tokrefl_not_kind) << MacroImplementationKind;
    return false;
  }
  // The declarations are injected where the decorated one ends. Inside an
  // export region (export { } or an exported namespace) they are exported
  // by it and must not say export again; after a single exported
  // declaration they need their own.
  const Decl *Entity = FTD ? static_cast<const Decl *>(FTD) : FD;
  const auto *ED = dyn_cast<ExportDecl>(Entity->getLexicalDeclContext());
  std::string Prefix = ED && !ED->hasBraces() ? "export " : "";
  std::string Text;
  auto Declare = [&](StringRef Params) {
    Text += Prefix + Head + "consteval " + FD->getName().str() + "!(" +
            Params.str() + ") = " + Impl + ";\n";
  };
  if (Form == 0 || Form == 2)
    Declare("...");
  if (Form == 0 || Form == 1)
    Declare("this ..., ...");
  SmallVector<Token, 32> Toks;
  if (!lexTextAtCall(Ctx, Text, "<std::meta::macro>", Toks))
    return false;
  Result = APValue(
      ReflectionValue::makeTokenSequence(TokenSequence::create(C, Toks)));
  return true;
}

bool meta::evaluateTokenReflection(unsigned BuiltinID, MetaContext &Ctx,
                                   ArrayRef<MetaArg> Args, APValue &Result) {
  int64_t Op = Args[0].getInt().getSExtValue();
  if (BuiltinID == Builtin::BI__builtin_ti_token_reflection && Op == 11)
    return macroDeclaration(Ctx, Args, Result);
  TokenReflections TR(Ctx);
  if (BuiltinID == Builtin::BI__builtin_ti_token_reflection_query) {
    // The predicates need no tokens.
    if (Op >= 2 && !TR.init())
      return false;
    return TR.query(Op, Args[1].getReflection(), Result);
  }
  return TR.init(/*Decorated=*/Op == 9) && TR.evaluate(Op, Args, Result);
}
