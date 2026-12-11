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
//    operator return_void (16c) is c ? then : T::operator return_void();
//  - a switch in which a case group ends with a value is a
//    chain of ?: on the value of the condition, held in a variable. Each arm
//    is a run of groups: those that fall through, up to one that ends with a
//    value (or the last group, which ends with a jump). A run of several
//    groups is one statement expression that goes to the group entered, so
//    declarations and jumps over them work as in the switch. Without a
//    default, the value when no label matches is T::operator return_void()
//    if the arms' type T has it (16c); else every enumerator must have a
//    label, and that value is undefined.
//
// A return, break or continue tail is a void statement expression that ends
// with it; ?: takes it as a throw operand (clang/AST/BlockExprValue.h).
// Tails that give no value are reported by the parser (';' is missing).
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

namespace {

class BlockValue {
public:
  BlockValue(Sema &S, Scope *Sc, llvm::SmallPtrSetImpl<Stmt *> &Tails)
      : S(S), Sc(Sc), Tails(Tails) {}

  /// Whether \p St, written last in a block, gives it a value.
  bool has(Stmt *St);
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
  /// T::operator return_void() for a missing else or default (16c), the
  /// value type \p T; else the error that the part is missing (\p Sw a
  /// switch, else an if at \p Loc). Null after an error.
  Expr *missingPart(QualType T, SourceLocation Loc, SwitchStmt *Sw,
                    ArrayRef<Group> G);
  /// The type of the ?: of the arms that are not jumps; null if none.
  QualType armsType(ArrayRef<std::pair<Expr *, Expr *>> Arms,
                    SourceLocation Loc, bool &Invalid);

  Sema &S;
  Scope *Sc;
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
  if (auto *If = dyn_cast<IfStmt>(St))
    // Without an else, the missing value is operator return_void's (or an
    // error, given when the then-branch's type is known).
    return !If->isConsteval() && has(If->getThen()) &&
           (!If->getElse() || has(If->getElse()));
  if (auto *Sw = dyn_cast<SwitchStmt>(St)) {
    SmallVector<Group, 4> G;
    if (groups(Sw, G) != Split::OK)
      return false;
    bool Any = false;
    for (Group &Gr : G)
      Any |= has(Gr.Stmts.back());
    // Without a default (and every enumerator labeled), the missing value
    // is operator return_void's (or an error, given when the arms' type is
    // known).
    return Any && endsSwitch(G.back());
  }
  return false;
}

/// A statement that leaves without a value: return, continue, a throw.
static bool isJumpStmt(Stmt *St) {
  if (auto *C = dyn_cast_or_null<CompoundStmt>(St))
    return !C->body_empty() && isJumpStmt(C->body_back());
  if (isa_and_nonnull<ReturnStmt, ContinueStmt>(St))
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

/// A use in \p St of a variable in \p Vars.
static const DeclRefExpr *findUse(Stmt *St,
                                  const llvm::SmallPtrSetImpl<VarDecl *> &Vars) {
  if (!St)
    return nullptr;
  if (auto *DRE = dyn_cast<DeclRefExpr>(St))
    if (auto *VD = dyn_cast<VarDecl>(DRE->getDecl()); VD && Vars.count(VD))
      return DRE;
  for (Stmt *Child : St->children())
    if (const DeclRefExpr *U = findUse(Child, Vars))
      return U;
  return nullptr;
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
  ExprResult E = S.ActOnStmtExpr(Sc, L, C, R, /*HasResult=*/Value != nullptr);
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
  if (auto *If = dyn_cast<IfStmt>(St)) {
    Expr *V;
    bool Unused;
    std::optional<Stmt *> Taken = If->getNondiscardedCase(S.Context);
    if (Taken && !*Taken) {
      // if constexpr, false, without an else: the then-branch gives the
      // type.
      Expr *T = build(If->getThen(), Unused);
      V = T ? missingPart(T->getType(), If->getIfLoc(), nullptr, {}) : nullptr;
      if (!V)
        return nullptr;
    } else if (Taken) {
      // if constexpr: the branch taken; the other is discarded.
      if (Stmt *Other = *Taken == If->getThen() ? If->getElse() : If->getThen())
        consume(Other);
      V = build(*Taken, Unused);
      if (!V)
        return nullptr;
      if (Unused) {
        // A branch is a block, so it is never a tail as written; kept for
        // safety.
        ExprResult F = S.ActOnFinishFullExpr(V, false);
        V = F.isUsable() ? F.get() : nullptr;
      }
    } else {
      Expr *T = build(If->getThen(), Unused);
      if (!T)
        return nullptr;
      Expr *E = If->getElse()
                    ? build(If->getElse(), Unused)
                    : missingPart(T->getType(), If->getIfLoc(), nullptr, {});
      if (!E)
        return nullptr;
      ExprResult R = S.ActOnConditionalOp(If->getIfLoc(), If->getElseLoc(),
                                          If->getCond(), T, E);
      if (R.isInvalid())
        return nullptr;
      V = R.get();
    }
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
  auto *Sw = cast<SwitchStmt>(St);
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
  // A run is entered at its group, not from the run before it: a variable
  // declared in an earlier run is not there.
  llvm::SmallPtrSet<VarDecl *, 4> Earlier;
  for (auto [B, E] : Runs) {
    for (unsigned I = B; I != E && !Earlier.empty(); ++I)
      for (Stmt *X : G[I].Stmts)
        if (const DeclRefExpr *U = findUse(X, Earlier)) {
          S.Diag(U->getLocation(), diag::err_ti_value_switch_later_use)
              << U->getDecl();
          consume(Sw);
          return nullptr;
        }
    for (unsigned I = B; I != E; ++I)
      for (Stmt *X : G[I].Stmts)
        if (auto *D = dyn_cast<DeclStmt>(X))
          for (Decl *Dc : D->decls())
            if (auto *V = dyn_cast<VarDecl>(Dc))
              Earlier.insert(V);
  }

  Expr *Default = nullptr;
  SmallVector<std::pair<Expr *, Expr *>, 4> Arms; // (test, value)
  for (auto [B, E] : Runs) {
    SmallVector<Stmt *, 16> Body;
    bool HasDefault = false;
    unsigned Entry = E - 1; // where a run is entered when no case matches
    for (unsigned I = B; I != E; ++I)
      if (G[I].Default) {
        HasDefault = true;
        Entry = I;
      }
    if (E - B > 1) {
      // int entry = test(B) ? 0 : test(B+1) ? 1 : ... : Entry - B;
      // the statements of group B+k are run when entry <= k. Declarations
      // are not guarded, so later groups see them; entering past one that
      // is initialized is the switch's error.
      QualType IntTy = Ctx.IntTy;
      auto Lit = [&](unsigned N) -> Expr * {
        return IntegerLiteral::Create(
            Ctx, llvm::APInt(Ctx.getIntWidth(IntTy), N), IntTy, Loc);
      };
      Expr *Index = Lit(Entry - B);
      for (unsigned I = E; I-- != B;) {
        if (I == Entry)
          continue;
        Expr *Test = groupTest(G[I], Ref);
        if (!Test)
          return nullptr;
        ExprResult C = S.ActOnConditionalOp(Loc, Loc, Test, Lit(I - B), Index);
        if (C.isInvalid())
          return nullptr;
        Index = C.get();
      }
      VarDecl *EV =
          VarDecl::Create(Ctx, S.CurContext, Loc, Loc, nullptr, IntTy,
                          Ctx.getTrivialTypeSourceInfo(IntTy, Loc), SC_None);
      EV->setImplicit();
      S.AddInitializerToDecl(EV, Index, /*DirectInit=*/false);
      if (EV->isInvalidDecl())
        return nullptr;
      Body.push_back(new (Ctx) DeclStmt(DeclGroupRef(EV), Loc, Loc));
      for (unsigned I = B; I + 1 < E; ++I)
        for (Stmt *X : G[I].Stmts) {
          if (auto *D = dyn_cast<DeclStmt>(X)) {
            for (Decl *Dc : D->decls())
              if (auto *V = dyn_cast<VarDecl>(Dc);
                  V && V->hasLocalStorage() && V->hasInit() &&
                  !isVacuousInit(V)) {
                // The next group's label enters past it.
                S.Diag(G[I + 1].Labels.front()->getBeginLoc(),
                       diag::err_switch_into_protected_scope);
                S.Diag(V->getLocation(), diag::note_protected_by_variable_init);
                consume(Sw);
                return nullptr;
              }
            Body.push_back(X);
            continue;
          }
          ExprResult Le = S.BuildBinOp(
              Sc, Loc, BO_LE,
              S.BuildDeclRefExpr(EV, IntTy, VK_LValue, Loc), Lit(I - B));
          if (Le.isInvalid())
            return nullptr;
          ExprResult F = S.ActOnFinishFullExpr(Le.get(), false);
          if (F.isInvalid())
            return nullptr;
          SourceLocation XL = X->getBeginLoc();
          Body.push_back(IfStmt::Create(Ctx, XL, IfStatementKind::Ordinary,
                                        nullptr, nullptr, F.get(), XL, XL, X));
        }
      Body.append(G[E - 1].Stmts.begin(), G[E - 1].Stmts.end());
    } else {
      Body.append(G[B].Stmts.begin(), G[B].Stmts.end());
    }
    SourceLocation L = G[B].Labels.front()->getBeginLoc(),
                   RL = G[E - 1].Stmts.back()->getEndLoc();
    Expr *V = has(G[E - 1].Stmts.back()) ? blockValue(Body, L, RL)
                                         : wrap(Body, nullptr, L, RL);
    if (!V)
      return nullptr;
    if (HasDefault) {
      Default = V;
      continue;
    }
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
  SmallVector<Stmt *, 3> Before;
  if (Sw->getInit())
    Before.push_back(Sw->getInit());
  if (DeclStmt *CV = Sw->getConditionVariableDeclStmt())
    Before.push_back(CV);
  Before.push_back(DS);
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
  if (!T.isNull() && T->isDependentType() && !T->isReferenceType()) {
    // T::operator return_void(), looked up when T is known.
    ASTContext &Ctx = S.Context;
    CXXScopeSpec SS;
    SS.Make(Ctx, Ctx.getTrivialTypeSourceInfo(T, Loc)->getTypeLoc(), Loc);
    DeclarationNameInfo Name(
        Ctx.DeclarationNames.getCXXOperatorName(OO_ReturnVoid), Loc);
    Expr *Callee = DependentScopeDeclRefExpr::Create(
        Ctx, SS.getWithLocInContext(Ctx), SourceLocation(), Name, nullptr);
    ExprResult C = S.BuildCallExpr(nullptr, Callee, Loc, {}, Loc);
    return C.isUsable() ? C.get() : nullptr;
  }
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
    if (If->isConsteval())
      return false;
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

StmtResult SemaTokenInjection::BuildBlockExprValue(
    Scope *Sc, CompoundStmt *Body, llvm::SmallPtrSetImpl<Stmt *> &Tails,
    bool &HasResult) {
  if (Body->body_empty() || Tails.empty())
    return Body;
  BlockValue V(SemaRef, Sc, Tails);
  Stmt *Last = Body->body_back();
  if (!V.has(Last)) {
    // An if or switch missing a part: no value, and no error about it.
    if (V.diagnose(Last))
      return StmtError();
    return Body;
  }
  SmallVector<Stmt *, 8> B;
  if (!V.lastWithValue(Body->body(), B))
    return StmtError();
  HasResult = true;
  return CompoundStmt::Create(getASTContext(), B,
                              Body->hasStoredFPFeatures()
                                  ? Body->getStoredFPFeatures()
                                  : FPOptionsOverride(),
                              Body->getLBracLoc(), Body->getRBracLoc());
}
