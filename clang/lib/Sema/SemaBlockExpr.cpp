//===--- SemaBlockExpr.cpp - Values of blocks, if and switch --------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// recon/spec/behavior.md 16a: the value of a block expression ({ ... }).
//
// The parser reads an expression written last in a block without ';' (and
// return, break, continue written so) as a tail and builds the statements
// as usual. When the block expression is complete, its last statement is
// given its value here:
//
//  - a tail is the value;
//  - a nested block with a value is a statement expression;
//  - an if with an else whose branches have values is c ? then : else, the
//    branches statement expressions (its init-statement and condition
//    variable around it): the type is that of ?: by construction;
//  - an if without an else whose then-branch has a value of a type T with
//    operator return void (16c) is c ? then : T::operator return void();
//  - if constexpr is the branch not discarded; if consteval is
//    f ? then : else, f a flag that an if consteval statement sets, so the
//    branch is chosen as that statement chooses it;
//  - a switch in which a case group ends with a value is a
//    chain of ?: on the value of the condition, held in a variable. Each arm
//    is a run of groups: those that fall through, up to one that ends with a
//    value (or the last group, which ends with a jump). A run of several
//    groups is one statement expression that goes to the group entered.
//    Declarations of the groups that need no initialization go ahead of the
//    runs, as they are in the scope of the whole switch; entering past one
//    that is initialized is the switch's error. Without a default, the
//    value when no label matches is T::operator return void() if the arms'
//    type T has it (16c); else every enumerator must have a label, and that
//    value is undefined.
//
// A return, break or continue tail is a void statement expression that ends
// with it; ?: takes it as a throw operand (clang/AST/BlockExprValue.h).
// Tails that give no value are reported by the parser (';' is missing).
//
// In a dependent context the value is not built: the if or switch stays as
// written, its tails marked in the AST (CompoundStmt::endsWithTail,
// SwitchCase::isAfterTail), the block expression of dependent type. Each
// instantiation transforms the tails as values and builds the value from
// its own statements (TreeTransform::TransformStmtExpr), so a discarded
// branch is not instantiated and the types are known.
//
//===----------------------------------------------------------------------===//

#include "clang/AST/ASTContext.h"
#include "clang/AST/BlockExprValue.h"
#include "clang/AST/Expr.h"
#include "clang/AST/StmtCXX.h"
#include "clang/Basic/Builtins.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Sema/Scope.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaTokenInjection.h"

using namespace clang;

/// A statement that leaves without a value: return, continue, a throw (and
/// break if \p Break), or a block that ends with one.
static bool isJumpStmt(Stmt *St, bool Break = false);

namespace {

class BlockValue {
public:
  BlockValue(Sema &S, Scope *Sc, unsigned Depth,
             llvm::SmallPtrSetImpl<Stmt *> &Tails)
      : S(S), Sc(Sc), Depth(Depth), Tails(Tails) {}

  /// Whether \p St, written last in a block, gives it a value.
  bool has(Stmt *St);
  /// A branch of an if that gives the value, or ends with a jump written as
  /// a statement (spec 16a: it takes the type of the other branches).
  bool hasOrJumps(Stmt *Branch) { return has(Branch) || isJumpStmt(Branch, true); }
  /// The value of a branch: hasOrJumps(Branch). Null after an error.
  Expr *branch(Stmt *Branch, bool &IsTail);
  /// \p St gives a value (has(St)), built at instantiation: marks the tails
  /// it is made of in the AST and removes them from Tails.
  void mark(Stmt *St);
  /// The value of \p St (has(St)): null after an error. TailOut tells
  /// whether it is a tail as written (a full expression already).
  Expr *build(Stmt *St, bool &IsTail);
  /// \p St written last does not give a value: the error for an if or a
  /// switch that is missing a part of one. Returns whether it reported one.
  bool diagnose(Stmt *St);
  /// The statements of \p Body, the last with its value.
  bool lastWithValue(ArrayRef<Stmt *> Body, SmallVectorImpl<Stmt *> &Out);

private:
  struct Group {
    SmallVector<SwitchCase *, 2> Labels;
    SmallVector<Stmt *, 4> Stmts;
    bool Default = false;
  };
  enum class Split { OK, NotGroups, NestedLabel, Break };
  Split groups(SwitchStmt *Sw, SmallVectorImpl<Group> &Out,
               SourceLocation *Where = nullptr);
  /// ({ Before... Value }); Value null: void.
  Expr *wrap(ArrayRef<Stmt *> Before, Expr *Value, SourceLocation L,
             SourceLocation R);
  Expr *blockValue(ArrayRef<Stmt *> Body, SourceLocation L, SourceLocation R);
  void consume(Stmt *St);
  /// Whether the labels of \p Sw, on an enumeration, name every enumerator
  /// (or the condition is dependent); else those missing go to \p Missing.
  bool covers(SwitchStmt *Sw, ArrayRef<Group> G,
              SmallVectorImpl<EnumConstantDecl *> *Missing = nullptr);
  /// Whether the last group of a switch ends it: with a value or a jump.
  bool endsSwitch(Group &Last);
  /// Whether the switch's value is \p Gr's group test: null after an error.
  Expr *groupTest(Group &Gr, llvm::function_ref<Expr *()> Ref);
  /// The value of an if written last (has(If)), with its init-statement and
  /// condition variable around it; null after an error.
  Expr *buildIf(IfStmt *If);
  /// The value of the branches of \p If: the branch taken of an if
  /// constexpr, else c ? then : else.
  Expr *ifBranchesValue(IfStmt *If);
  /// The value of a switch written last (has(Sw)): a chain of ?: on the
  /// value of its condition; null after an error.
  Expr *buildSwitch(SwitchStmt *Sw);
  /// The declarations of the groups \p G of \p Sw that go ahead of the
  /// runs, into \p Hoisted; false after an error.
  bool hoistDeclarations(SwitchStmt *Sw, ArrayRef<Group> G,
                         SmallVectorImpl<Stmt *> &Hoisted,
                         llvm::SmallPtrSetImpl<Stmt *> &IsHoisted);
  /// The value of the run of groups [\p B, \p E) of \p G; \p HasDefault:
  /// it has the default label. Null after an error.
  Expr *runValue(MutableArrayRef<Group> G, unsigned B, unsigned E,
                 const llvm::SmallPtrSetImpl<Stmt *> &IsHoisted,
                 llvm::function_ref<Expr *()> Ref, SourceLocation Loc,
                 bool &HasDefault);
  /// The statements of a run [\p B, \p E) of several groups but the last,
  /// into \p Body: each guarded by the group the run is entered at
  /// (\p Entry when no case matches). False after an error.
  bool guardedRunBody(MutableArrayRef<Group> G, unsigned B, unsigned E,
                      unsigned Entry,
                      const llvm::SmallPtrSetImpl<Stmt *> &IsHoisted,
                      llvm::function_ref<Expr *()> Ref, SourceLocation Loc,
                      SmallVectorImpl<Stmt *> &Body);
  /// Whether the switch's value enters the run [\p B, \p E): the group
  /// tests joined by ||. Null after an error.
  Expr *runTest(MutableArrayRef<Group> G, unsigned B, unsigned E,
                llvm::function_ref<Expr *()> Ref, SourceLocation Loc);
  /// T::operator return void() for a missing else or default (16c), the
  /// value type \p T; else the error that the part is missing (\p Sw a
  /// switch, else an if at \p Loc). Null after an error.
  Expr *missingPart(QualType T, SourceLocation Loc, SwitchStmt *Sw,
                    ArrayRef<Group> G);
  /// The type of the ?: of the arms that are not jumps; null if none.
  QualType armsType(ArrayRef<std::pair<Expr *, Expr *>> Arms,
                    SourceLocation Loc, bool &Invalid);
  /// Whether the evaluation is constant, as if consteval decides it:
  /// ({ bool f = false; if consteval { f = true; } f }). Null after an error.
  Expr *constevalFlag(SourceLocation Loc);

  Sema &S;
  Scope *Sc;
  unsigned Depth; // of the statement expressions made
  llvm::SmallPtrSetImpl<Stmt *> &Tails;
};

} // namespace

bool BlockValue::has(Stmt *St) {
  if (!St)
    return false;
  if (Tails.count(St))
    return true;
  if (auto *C = dyn_cast<CompoundStmt>(St))
    return !C->body_empty() && has(C->body_back());
  if (auto *If = dyn_cast<IfStmt>(St)) {
    // if constexpr: the branch kept (at an instantiation the other is an
    // empty block); none (false, no else): void, no value (user ruling).
    if (std::optional<Stmt *> Taken = If->getNondiscardedCase(S.Context))
      return *Taken && has(*Taken);
    // Without an else, the missing value is operator return void's (or an
    // error, given when the then-branch's type is known).
    // A branch ending with return, break, continue or throw written as a
    // statement takes the type of the other (spec 16a); one has the value.
    Stmt *Then = If->getThen(), *Else = If->getElse();
    if (!Else)
      return has(Then);
    return hasOrJumps(Then) && hasOrJumps(Else) && (has(Then) || has(Else));
  }
  if (auto *Sw = dyn_cast<SwitchStmt>(St)) {
    SmallVector<Group, 4> G;
    if (groups(Sw, G) != Split::OK)
      return false;
    bool Any = false;
    for (Group &Gr : G)
      Any |= has(Gr.Stmts.back());
    // Without a default (and every enumerator labeled), the missing value
    // is operator return void's (or an error, given when the arms' type is
    // known).
    return Any && endsSwitch(G.back());
  }
  return false;
}

void BlockValue::mark(Stmt *St) {
  // A tail: its block or label is marked by the caller.
  if (Tails.erase(St))
    return;
  if (auto *C = dyn_cast<CompoundStmt>(St)) {
    Stmt *Last = C->body_back();
    C->setEndsWithTail(Tails.count(Last));
    mark(Last);
    return;
  }
  if (auto *If = dyn_cast<IfStmt>(St)) {
    std::optional<Stmt *> Taken = If->getNondiscardedCase(S.Context);
    Stmt *Kept = Taken ? *Taken : nullptr;
    for (Stmt *B : {If->getThen(), If->getElse()}) {
      if (!B)
        continue;
      if (Kept && B != Kept)
        consume(B); // discarded, as build() does
      else if (has(B))
        mark(B);
    }
    return;
  }
  auto *Sw = cast<SwitchStmt>(St);
  SmallVector<Group, 4> G;
  groups(Sw, G);
  for (unsigned I = 0; I != G.size(); ++I) {
    Stmt *Last = G[I].Stmts.back();
    if (!has(Last))
      continue;
    if (Tails.count(Last)) {
      if (I + 1 != G.size())
        G[I + 1].Labels.front()->setAfterTail();
      else
        cast<CompoundStmt>(Sw->getBody())->setEndsWithTail();
    }
    mark(Last);
  }
}

static bool isJumpStmt(Stmt *St, bool Break) {
  if (auto *C = dyn_cast_or_null<CompoundStmt>(St))
    return !C->body_empty() && isJumpStmt(C->body_back(), Break);
  if (isa_and_nonnull<ReturnStmt, ContinueStmt>(St))
    return true;
  if (Break && isa_and_nonnull<BreakStmt>(St))
    return true;
  auto *E = dyn_cast_or_null<Expr>(St);
  return E && isa<CXXThrowExpr>(E->IgnoreImplicit()->IgnoreParens());
}

/// The condition's type before integral promotion.
static QualType conditionType(SwitchStmt *Sw) {
  const Expr *E = Sw->getCond();
  while (const auto *IC = dyn_cast<ImplicitCastExpr>(E)) {
    if (IC->getCastKind() != CK_IntegralCast &&
        IC->getCastKind() != CK_LValueToRValue &&
        IC->getCastKind() != CK_NoOp)
      break;
    E = IC->getSubExpr();
  }
  return E->IgnoreParens()->getType();
}

bool BlockValue::covers(SwitchStmt *Sw, ArrayRef<Group> G,
                        SmallVectorImpl<EnumConstantDecl *> *Missing) {
  QualType T = conditionType(Sw);
  if (T->isDependentType() || Sw->getCond()->isValueDependent())
    return true;
  EnumDecl *ED = T->getAsEnumDecl();
  if (!ED || !(ED = ED->getDefinition()))
    return false;
  SmallVector<std::pair<llvm::APSInt, llvm::APSInt>, 8> Ranges;
  for (const Group &Gr : G)
    for (SwitchCase *SC : Gr.Labels)
      if (auto *CS = dyn_cast<CaseStmt>(SC)) {
        if (CS->getLHS()->isValueDependent() ||
            (CS->getRHS() && CS->getRHS()->isValueDependent()))
          return true;
        llvm::APSInt Lo = CS->getLHS()->EvaluateKnownConstInt(S.Context);
        llvm::APSInt Hi =
            CS->getRHS() ? CS->getRHS()->EvaluateKnownConstInt(S.Context) : Lo;
        Ranges.push_back({Lo, Hi});
      }
  bool All = true;
  for (EnumConstantDecl *ECD : ED->enumerators()) {
    const llvm::APSInt &V = ECD->getInitVal();
    bool Found = llvm::any_of(Ranges, [&](auto &R) {
      return llvm::APSInt::compareValues(R.first, V) <= 0 &&
             llvm::APSInt::compareValues(V, R.second) <= 0;
    });
    if (!Found) {
      All = false;
      if (!Missing)
        return false;
      Missing->push_back(ECD);
    }
  }
  return All;
}

bool BlockValue::endsSwitch(Group &Last) {
  return has(Last.Stmts.back()) || isJumpStmt(Last.Stmts.back());
}

/// Whether \p V's initialization does nothing (a trivial default
/// constructor), so a jump may pass it.
static bool isVacuousInit(VarDecl *V) {
  const Expr *Init = V->getInit()->IgnoreImplicit();
  if (const auto *CE = dyn_cast<CXXConstructExpr>(Init))
    return CE->getConstructor()->isTrivial() && CE->getNumArgs() == 0;
  return false;
}

/// Whether \p St contains a case label of the switch it is in, or a break
/// that leaves it (not those of nested switches and loops, or of other
/// functions).
static bool findInGroup(Stmt *St, bool &Label, SourceLocation &Where) {
  if (!St)
    return false;
  if (isa<SwitchCase>(St)) {
    Label = true;
    Where = St->getBeginLoc();
    return true;
  }
  if (isa<BreakStmt>(St)) {
    Label = false;
    Where = St->getBeginLoc();
    return true;
  }
  if (isa<SwitchStmt, ForStmt, WhileStmt, DoStmt, CXXForRangeStmt,
          LambdaExpr, BlockExpr, CapturedStmt>(St))
    return false;
  for (Stmt *Child : St->children())
    if (findInGroup(Child, Label, Where))
      return true;
  return false;
}

BlockValue::Split BlockValue::groups(SwitchStmt *Sw, SmallVectorImpl<Group> &Out,
                                     SourceLocation *Where) {
  auto *Body = dyn_cast_or_null<CompoundStmt>(Sw->getBody());
  if (!Body || Body->body_empty())
    return Split::NotGroups;
  for (Stmt *T : Body->body()) {
    if (isa<SwitchCase>(T)) {
      Out.emplace_back();
      while (auto *SC = dyn_cast<SwitchCase>(T)) {
        Out.back().Labels.push_back(SC);
        Out.back().Default |= isa<DefaultStmt>(SC);
        T = SC->getSubStmt();
      }
    } else if (Out.empty()) {
      return Split::NotGroups;
    }
    Out.back().Stmts.push_back(T);
  }
  for (Group &G : Out)
    for (Stmt *T : G.Stmts) {
      bool Label;
      SourceLocation W;
      if (findInGroup(T, Label, W)) {
        if (Where)
          *Where = W;
        return Label ? Split::NestedLabel : Split::Break;
      }
    }
  return Split::OK;
}

void BlockValue::consume(Stmt *St) {
  if (!St)
    return;
  Tails.erase(St);
  for (Stmt *Child : St->children())
    consume(Child);
}

Expr *BlockValue::wrap(ArrayRef<Stmt *> Before, Expr *Value, SourceLocation L,
                       SourceLocation R) {
  SmallVector<Stmt *, 8> B(Before.begin(), Before.end());
  if (Value)
    B.push_back(Value);
  S.ActOnStartStmtExpr();
  CompoundStmt *C =
      CompoundStmt::Create(S.Context, B, FPOptionsOverride(), L, R);
  ExprResult E = S.BuildStmtExpr(L, C, R, Depth, /*HasResult=*/Value != nullptr);
  return E.isUsable() ? E.get() : nullptr;
}

bool BlockValue::lastWithValue(ArrayRef<Stmt *> Body,
                               SmallVectorImpl<Stmt *> &Out) {
  bool IsTail;
  Expr *Last = build(Body.back(), IsTail);
  if (!Last)
    return false;
  if (!IsTail) {
    // What is made here is an expression statement of its own.
    ExprResult F = S.ActOnFinishFullExpr(Last, /*DiscardedValue=*/false);
    if (F.isInvalid())
      return false;
    Last = F.get();
  }
  Out.append(Body.begin(), Body.end() - 1);
  Out.push_back(Last);
  return true;
}

Expr *BlockValue::blockValue(ArrayRef<Stmt *> Body, SourceLocation L,
                             SourceLocation R) {
  SmallVector<Stmt *, 8> B;
  if (!lastWithValue(Body, B))
    return nullptr;
  Expr *Last = cast<Expr>(B.pop_back_val());
  return wrap(B, Last, L, R);
}

Expr *BlockValue::branch(Stmt *Branch, bool &IsTail) {
  if (has(Branch))
    return build(Branch, IsTail);
  // Its statements in a void statement expression that ends with the jump
  // (isJumpOperand).
  IsTail = false;
  auto *C = dyn_cast<CompoundStmt>(Branch);
  if (!C)
    return wrap(Branch, nullptr, Branch->getBeginLoc(), Branch->getEndLoc());
  return wrap(C->body(), nullptr, C->getLBracLoc(), C->getRBracLoc());
}

Expr *BlockValue::build(Stmt *St, bool &IsTail) {
  IsTail = false;
  if (Tails.erase(St)) {
    if (auto *E = dyn_cast<Expr>(St)) {
      IsTail = true;
      return E;
    }
    // return, break, continue: a void expression that is the jump.
    return wrap(St, nullptr, St->getBeginLoc(), St->getEndLoc());
  }
  if (auto *C = dyn_cast<CompoundStmt>(St))
    return blockValue(C->body(), C->getLBracLoc(), C->getRBracLoc());
  if (auto *If = dyn_cast<IfStmt>(St))
    return buildIf(If);
  return buildSwitch(cast<SwitchStmt>(St));
}

Expr *BlockValue::ifBranchesValue(IfStmt *If) {
  bool Unused;
  std::optional<Stmt *> Taken = If->getNondiscardedCase(S.Context);
  if (Taken) {
    // if constexpr: the branch taken; the other is discarded.
    if (Stmt *Other = *Taken == If->getThen() ? If->getElse() : If->getThen())
      consume(Other);
    Expr *V = build(*Taken, Unused);
    if (!V || !Unused)
      return V;
    // A branch is a block, so it is never a tail as written; kept for
    // safety.
    ExprResult F = S.ActOnFinishFullExpr(V, false);
    return F.isUsable() ? F.get() : nullptr;
  }
  Expr *T = branch(If->getThen(), Unused);
  if (!T)
    return nullptr;
  Expr *E = If->getElse()
                ? branch(If->getElse(), Unused)
                : missingPart(T->getType(), If->getIfLoc(), nullptr, {});
  if (!E)
    return nullptr;
  Expr *Cond = If->getCond();
  if (If->isConsteval()) {
    // if consteval: the then-branch in a constant evaluation; if
    // !consteval: the else-branch.
    Cond = constevalFlag(If->getIfLoc());
    if (!Cond)
      return nullptr;
    if (If->isNegatedConsteval())
      std::swap(T, E);
  }
  ExprResult R =
      S.ActOnConditionalOp(If->getIfLoc(), If->getElseLoc(), Cond, T, E);
  return R.isInvalid() ? nullptr : R.get();
}

Expr *BlockValue::buildIf(IfStmt *If) {
  Expr *V = ifBranchesValue(If);
  if (!V)
    return nullptr;
  SmallVector<Stmt *, 2> Before;
  if (If->getInit())
    Before.push_back(If->getInit());
  if (DeclStmt *CV = If->getConditionVariableDeclStmt())
    Before.push_back(CV);
  if (Before.empty())
    return V;
  ExprResult F = S.ActOnFinishFullExpr(V, false);
  if (F.isInvalid())
    return nullptr;
  return wrap(Before, F.get(), If->getBeginLoc(), If->getEndLoc());
}

bool BlockValue::hoistDeclarations(SwitchStmt *Sw, ArrayRef<Group> G,
                                   SmallVectorImpl<Stmt *> &Hoisted,
                                   llvm::SmallPtrSetImpl<Stmt *> &IsHoisted) {
  // The declarations of the groups are in the scope of the whole switch, so
  // later groups and runs may use them. Those that need no initialization
  // go ahead of the runs; one that is initialized (or variably modified)
  // and followed by a label is the switch's error, entering past it. Static
  // and thread-local variables stay where they are written.
  for (unsigned I = 0; I != G.size(); ++I)
    for (Stmt *X : G[I].Stmts) {
      auto *D = dyn_cast<DeclStmt>(X);
      if (!D)
        continue;
      bool Hoist = true;
      for (Decl *Dc : D->decls()) {
        auto *V = dyn_cast<VarDecl>(Dc);
        if (!V)
          continue;
        if (!V->hasLocalStorage()) {
          Hoist = false;
          continue;
        }
        bool VM = V->getType()->isVariablyModifiedType();
        if (!VM && (!V->hasInit() || isVacuousInit(V)))
          continue;
        Hoist = false;
        if (I + 1 != G.size()) {
          // The next group's label enters past it.
          S.Diag(G[I + 1].Labels.front()->getBeginLoc(),
                 diag::err_switch_into_protected_scope);
          S.Diag(V->getLocation(), VM ? diag::note_protected_by_vla
                                      : diag::note_protected_by_variable_init);
          consume(Sw);
          return false;
        }
      }
      if (Hoist) {
        Hoisted.push_back(D);
        IsHoisted.insert(D);
      }
    }
  return true;
}

bool BlockValue::guardedRunBody(MutableArrayRef<Group> G, unsigned B,
                                unsigned E, unsigned Entry,
                                const llvm::SmallPtrSetImpl<Stmt *> &IsHoisted,
                                llvm::function_ref<Expr *()> Ref,
                                SourceLocation Loc,
                                SmallVectorImpl<Stmt *> &Body) {
  // int entry = test(B) ? 0 : test(B+1) ? 1 : ... : Entry - B;
  // the statements of group B+k are run when entry <= k. Declarations left
  // in it (static variables) are not guarded, so later groups see them.
  ASTContext &Ctx = S.Context;
  QualType IntTy = Ctx.IntTy;
  auto Lit = [&](unsigned N) -> Expr * {
    return IntegerLiteral::Create(Ctx, llvm::APInt(Ctx.getIntWidth(IntTy), N),
                                  IntTy, Loc);
  };
  Expr *Index = Lit(Entry - B);
  for (unsigned I = E; I-- != B;) {
    if (I == Entry)
      continue;
    Expr *Test = groupTest(G[I], Ref);
    if (!Test)
      return false;
    ExprResult C = S.ActOnConditionalOp(Loc, Loc, Test, Lit(I - B), Index);
    if (C.isInvalid())
      return false;
    Index = C.get();
  }
  VarDecl *EV =
      VarDecl::Create(Ctx, S.CurContext, Loc, Loc, nullptr, IntTy,
                      Ctx.getTrivialTypeSourceInfo(IntTy, Loc), SC_None);
  EV->setImplicit();
  S.AddInitializerToDecl(EV, Index, /*DirectInit=*/false);
  if (EV->isInvalidDecl())
    return false;
  Body.push_back(new (Ctx) DeclStmt(DeclGroupRef(EV), Loc, Loc));
  for (unsigned I = B; I + 1 < E; ++I)
    for (Stmt *X : G[I].Stmts) {
      if (IsHoisted.count(X))
        continue;
      if (isa<DeclStmt>(X)) {
        Body.push_back(X);
        continue;
      }
      ExprResult Le = S.BuildBinOp(
          Sc, Loc, BO_LE, S.BuildDeclRefExpr(EV, IntTy, VK_LValue, Loc),
          Lit(I - B));
      if (Le.isInvalid())
        return false;
      ExprResult F = S.ActOnFinishFullExpr(Le.get(), false);
      if (F.isInvalid())
        return false;
      SourceLocation XL = X->getBeginLoc();
      Body.push_back(IfStmt::Create(Ctx, XL, IfStatementKind::Ordinary, nullptr,
                                    nullptr, F.get(), XL, XL, X));
    }
  return true;
}

Expr *BlockValue::runValue(MutableArrayRef<Group> G, unsigned B, unsigned E,
                           const llvm::SmallPtrSetImpl<Stmt *> &IsHoisted,
                           llvm::function_ref<Expr *()> Ref, SourceLocation Loc,
                           bool &HasDefault) {
  // The statements of group I that stay in its run.
  auto Kept = [&](unsigned I) {
    return llvm::make_filter_range(
        G[I].Stmts, [&](Stmt *X) { return !IsHoisted.count(X); });
  };
  SmallVector<Stmt *, 16> Body;
  HasDefault = false;
  unsigned Entry = E - 1; // where a run is entered when no case matches
  for (unsigned I = B; I != E; ++I)
    if (G[I].Default) {
      HasDefault = true;
      Entry = I;
    }
  if (E - B > 1 && !guardedRunBody(G, B, E, Entry, IsHoisted, Ref, Loc, Body))
    return nullptr;
  llvm::append_range(Body, Kept(E - 1));
  SourceLocation L = G[B].Labels.front()->getBeginLoc(),
                 RL = G[E - 1].Stmts.back()->getEndLoc();
  return has(G[E - 1].Stmts.back()) ? blockValue(Body, L, RL)
                                    : wrap(Body, nullptr, L, RL);
}

Expr *BlockValue::runTest(MutableArrayRef<Group> G, unsigned B, unsigned E,
                          llvm::function_ref<Expr *()> Ref,
                          SourceLocation Loc) {
  Expr *Test = nullptr;
  for (unsigned I = B; I != E; ++I) {
    Expr *One = groupTest(G[I], Ref);
    if (!One)
      return nullptr;
    if (Test) {
      ExprResult Or = S.BuildBinOp(Sc, Loc, BO_LOr, Test, One);
      if (Or.isInvalid())
        return nullptr;
      One = Or.get();
    }
    Test = One;
  }
  return Test;
}

Expr *BlockValue::buildSwitch(SwitchStmt *Sw) {
  SmallVector<Group, 4> G;
  groups(Sw, G);
  ASTContext &Ctx = S.Context;
  SourceLocation Loc = Sw->getSwitchLoc();
  // The condition's value, once, in a variable of its (promoted) type.
  Expr *Cond = Sw->getCond();
  QualType T = Cond->getType().getUnqualifiedType();
  VarDecl *VD = VarDecl::Create(Ctx, S.CurContext, Loc, Loc, nullptr, T,
                                Ctx.getTrivialTypeSourceInfo(T, Loc), SC_None);
  VD->setImplicit();
  S.AddInitializerToDecl(VD, Cond, /*DirectInit=*/false);
  if (VD->isInvalidDecl())
    return nullptr;
  auto *DS = new (Ctx) DeclStmt(DeclGroupRef(VD), Loc, Loc);
  auto Ref = [&]() -> Expr * {
    return S.BuildDeclRefExpr(VD, T.getNonReferenceType(), VK_LValue, Loc);
  };
  // Runs of groups: up to one that ends with a value, or the last group.
  SmallVector<std::pair<unsigned, unsigned>, 4> Runs;
  for (unsigned I = 0, B = 0; I != G.size(); ++I)
    if (has(G[I].Stmts.back()) || I + 1 == G.size()) {
      Runs.push_back({B, I + 1});
      B = I + 1;
    }
  SmallVector<Stmt *, 4> Hoisted;
  llvm::SmallPtrSet<Stmt *, 4> IsHoisted;
  if (!hoistDeclarations(Sw, G, Hoisted, IsHoisted))
    return nullptr;
  Expr *Default = nullptr;
  SmallVector<std::pair<Expr *, Expr *>, 4> Arms; // (test, value)
  for (auto [B, E] : Runs) {
    bool HasDefault;
    Expr *V = runValue(G, B, E, IsHoisted, Ref, Loc, HasDefault);
    if (!V)
      return nullptr;
    if (HasDefault) {
      Default = V;
      continue;
    }
    Expr *Test = runTest(G, B, E, Ref, Loc);
    if (!Test)
      return nullptr;
    Arms.push_back({Test, V});
  }
  Expr *V = Default;
  if (!V) {
    bool Invalid = false;
    QualType AT = armsType(Arms, Loc, Invalid);
    if (Invalid)
      return nullptr;
    V = missingPart(AT, Loc, Sw, G);
    if (!V) {
      consume(Sw);
      return nullptr;
    }
  }
  for (auto &A : llvm::reverse(Arms)) {
    ExprResult R = S.ActOnConditionalOp(Loc, Loc, A.first, A.second, V);
    if (R.isInvalid())
      return nullptr;
    V = R.get();
  }
  ExprResult F = S.ActOnFinishFullExpr(V, false);
  if (F.isInvalid())
    return nullptr;
  SmallVector<Stmt *, 8> Before;
  if (Sw->getInit())
    Before.push_back(Sw->getInit());
  if (DeclStmt *CV = Sw->getConditionVariableDeclStmt())
    Before.push_back(CV);
  Before.push_back(DS);
  llvm::append_range(Before, Hoisted);
  return wrap(Before, F.get(), Sw->getBeginLoc(), Sw->getEndLoc());
}

Expr *BlockValue::groupTest(Group &Gr, llvm::function_ref<Expr *()> Ref) {
  SourceLocation Loc = Gr.Labels.front()->getBeginLoc();
  Expr *Test = nullptr;
  for (SwitchCase *SC : Gr.Labels) {
    auto *CS = dyn_cast<CaseStmt>(SC);
    if (!CS)
      continue; // default: entered when no case matches
    ExprResult One;
    if (Expr *Hi = CS->getRHS()) {
      ExprResult Lo = S.BuildBinOp(Sc, Loc, BO_GE, Ref(), CS->getLHS());
      ExprResult Up = S.BuildBinOp(Sc, Loc, BO_LE, Ref(), Hi);
      if (Lo.isInvalid() || Up.isInvalid())
        return nullptr;
      One = S.BuildBinOp(Sc, Loc, BO_LAnd, Lo.get(), Up.get());
    } else {
      One = S.BuildBinOp(Sc, Loc, BO_EQ, Ref(), CS->getLHS());
    }
    if (One.isInvalid())
      return nullptr;
    if (Test) {
      One = S.BuildBinOp(Sc, Loc, BO_LOr, Test, One.get());
      if (One.isInvalid())
        return nullptr;
    }
    Test = One.get();
  }
  if (!Test) // only default: never chosen by a test
    Test = S.ActOnCXXBoolLiteral(Loc, tok::kw_false).get();
  return Test;
}

Expr *BlockValue::missingPart(QualType T, SourceLocation Loc, SwitchStmt *Sw,
                              ArrayRef<Group> G) {
  ExprResult R = S.TokenInjection().buildReturnVoidCall(T, Loc);
  if (R.isInvalid())
    return nullptr;
  if (R.isUsable())
    return R.get();
  if (!Sw) {
    S.Diag(Loc, diag::err_ti_value_part_missing) << 0;
    return nullptr;
  }
  SmallVector<EnumConstantDecl *, 8> Missing;
  if (covers(Sw, G, &Missing)) {
    // Every enumerator has a label: a value no label matches is undefined
    // (not a constant in constant evaluation).
    ExprResult U = S.BuildBuiltinCallExpr(
        Loc, Builtin::BI__builtin_unreachable, MultiExprArg());
    return U.isUsable() ? U.get() : nullptr;
  }
  if (Missing.empty()) {
    S.Diag(Sw->getSwitchLoc(), diag::err_ti_value_part_missing) << 1;
  } else {
    std::string List;
    for (EnumConstantDecl *ECD : Missing)
      List += (List.empty() ? "'" : ", '") + ECD->getNameAsString() + "'";
    S.Diag(Sw->getSwitchLoc(), diag::err_ti_value_switch_enum_missing)
        << conditionType(Sw) << List;
  }
  return nullptr;
}

QualType BlockValue::armsType(ArrayRef<std::pair<Expr *, Expr *>> Arms,
                              SourceLocation Loc, bool &Invalid) {
  // The arms combined as ?: combines them, on stand-ins for the values.
  ASTContext &Ctx = S.Context;
  Expr *Acc = nullptr;
  for (auto &A : llvm::reverse(Arms)) {
    Expr *V = A.second;
    if (isJumpOperand(V))
      continue;
    auto *O = new (Ctx) OpaqueValueExpr(Loc, V->getType(), V->getValueKind(),
                                        V->getObjectKind());
    if (!Acc) {
      Acc = O;
      continue;
    }
    auto *C = new (Ctx) OpaqueValueExpr(Loc, Ctx.BoolTy, VK_PRValue);
    ExprResult R = S.ActOnConditionalOp(Loc, Loc, C, O, Acc);
    if (R.isInvalid()) {
      Invalid = true;
      return QualType();
    }
    Acc = R.get();
  }
  return Acc ? Acc->getType() : QualType();
}

bool BlockValue::diagnose(Stmt *St) {
  if (auto *C = dyn_cast<CompoundStmt>(St)) {
    return !C->body_empty() && diagnose(C->body_back());
  }
  if (auto *If = dyn_cast<IfStmt>(St)) {
    if (std::optional<Stmt *> Taken = If->getNondiscardedCase(S.Context)) {
      if (*Taken)
        return diagnose(*Taken);
      // False without an else: void; the discarded branch's tails are not
      // missing a ';'.
      consume(If->getThen());
      return false;
    }
    bool T = has(If->getThen());
    if (!If->getElse())
      return false; // has(If) unless the then-branch has no value
    bool E = has(If->getElse());
    if (T && !E)
      return diagnose(If->getElse());
    if (!T && E)
      return diagnose(If->getThen());
    return false;
  }
  auto *Sw = dyn_cast<SwitchStmt>(St);
  if (!Sw)
    return false;
  SmallVector<Group, 4> G;
  SourceLocation Where;
  Split K = groups(Sw, G, &Where);
  if (K == Split::NotGroups || K == Split::NestedLabel)
    return false;
  bool Any = false;
  for (Group &Gr : G)
    Any |= has(Gr.Stmts.back());
  if (!Any)
    return false;
  if (K == Split::Break)
    S.Diag(Where, diag::err_ti_value_switch_break);
  else if (!endsSwitch(G.back()))
    S.Diag(G.back().Labels.front()->getBeginLoc(),
           diag::err_ti_value_switch_group);
  else
    return false;
  consume(Sw);
  return true;
}

Expr *BlockValue::constevalFlag(SourceLocation Loc) {
  ASTContext &Ctx = S.Context;
  QualType B = Ctx.BoolTy;
  VarDecl *VD = VarDecl::Create(Ctx, S.CurContext, Loc, Loc, nullptr, B,
                                Ctx.getTrivialTypeSourceInfo(B, Loc), SC_None);
  VD->setImplicit();
  S.AddInitializerToDecl(VD, S.ActOnCXXBoolLiteral(Loc, tok::kw_false).get(),
                         /*DirectInit=*/false);
  if (VD->isInvalidDecl())
    return nullptr;
  auto Ref = [&]() -> Expr * {
    return S.BuildDeclRefExpr(VD, B, VK_LValue, Loc);
  };
  ExprResult Set = S.BuildBinOp(Sc, Loc, BO_Assign, Ref(),
                                S.ActOnCXXBoolLiteral(Loc, tok::kw_true).get());
  if (Set.isUsable())
    Set = S.ActOnFinishFullExpr(Set.get(), /*DiscardedValue=*/true);
  ExprResult Value = S.ActOnStmtExprResult(Ref());
  if (Value.isUsable())
    Value = S.ActOnFinishFullExpr(Value.get(), /*DiscardedValue=*/false);
  if (!Set.isUsable() || !Value.isUsable())
    return nullptr;
  Stmt *Then = CompoundStmt::Create(Ctx, Set.get(), FPOptionsOverride(), Loc,
                                    Loc);
  Stmt *If =
      IfStmt::Create(Ctx, Loc, IfStatementKind::ConstevalNonNegated, nullptr,
                     nullptr, nullptr, Loc, Loc, Then);
  Stmt *Before[] = {new (Ctx) DeclStmt(DeclGroupRef(VD), Loc, Loc), If};
  return wrap(Before, Value.get(), Loc, Loc);
}

ExprResult SemaTokenInjection::BuildBlockExpr(
    Scope *Sc, unsigned TemplateDepth, SourceLocation LParenLoc,
    CompoundStmt *Body, SourceLocation RParenLoc,
    llvm::SmallPtrSetImpl<Stmt *> &Tails, bool HasResult) {
  Sema &S = SemaRef;
  auto Plain = [&](CompoundStmt *C, bool HasValue) {
    return S.BuildStmtExpr(LParenLoc, C, RParenLoc, TemplateDepth, HasValue);
  };
  if (Body->body_empty() || Tails.empty())
    return Plain(Body, HasResult);
  BlockValue V(S, Sc, TemplateDepth, Tails);
  Stmt *Last = Body->body_back();
  if (!V.has(Last)) {
    // An if or switch missing a part: no value, and no error about it.
    if (V.diagnose(Last)) {
      S.ActOnStmtExprError();
      return ExprError();
    }
    return Plain(Body, HasResult);
  }
  if (S.CurContext->isDependentContext()) {
    // Built by each instantiation (TreeTransform::TransformStmtExpr).
    V.mark(Body);
    if (S.hasAnyUnrecoverableErrorsInThisFunction())
      S.DiscardCleanupsInEvaluationContext();
    S.PopExpressionEvaluationContext();
    ASTContext &Ctx = getASTContext();
    return new (Ctx)
        StmtExpr(Body, Ctx.DependentTy, LParenLoc, RParenLoc, TemplateDepth);
  }
  SmallVector<Stmt *, 8> B;
  if (!V.lastWithValue(Body->body(), B)) {
    S.ActOnStmtExprError();
    return ExprError();
  }
  return Plain(CompoundStmt::Create(getASTContext(), B,
                                    Body->hasStoredFPFeatures()
                                        ? Body->getStoredFPFeatures()
                                        : FPOptionsOverride(),
                                    Body->getLBracLoc(), Body->getRBracLoc()),
               /*HasValue=*/true);
}
