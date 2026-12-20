//===--- InterpBuiltinMeta.cpp - Metafunction builtins in the VM ----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The bytecode adapter of the evaluator-independent metafunction core
// (Meta/MetaEval.h): converts the arguments on the stack into MetaArgs and the
// APValue result back into a stack value. The classic adapter is in
// ExprConstant.cpp.
//
// Sections: arguments and results; errors thrown as std::meta::exception;
// class values; evaluations nested in a running evaluation.
//
//===----------------------------------------------------------------------===//

#include "InterpBuiltinMeta.h"
#include "../Meta/MetaEval.h"
#include "Boolean.h"
#include "Context.h"
#include "EvalSettings.h"
#include "Interp.h"
#include "InterpBuiltinDiag.h"
#include "InterpHelpers.h"
#include "InterpState.h"
#include "PrimType.h"
#include "Program.h"
#include "RawMemory.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Expr.h"
#include "clang/AST/SemaProxy.h"
#include "clang/AST/TokenInjectionSema.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/Support/TimeProfiler.h"

using namespace clang;
using namespace clang::interp;

/// Whether \p FD is a function of <meta> (declared in namespace std::meta or
/// in a namespace or class nested in it).
static bool isMetaLibraryFunction(const FunctionDecl *FD) {
  for (const DeclContext *DC = FD->getDeclContext(); DC; DC = DC->getParent())
    if (const auto *NS = dyn_cast<NamespaceDecl>(DC);
        NS && NS->getIdentifier() && NS->getName() == "meta" &&
        NS->getParent()->getRedeclContext()->isStdNamespace())
      return true;
  return false;
}

/// The frame of the metafunction call a builtin running in frame \p F serves:
/// the outermost of the consecutive <meta> frames from \p F up, i.e. the
/// <meta> function the program called; \p F itself if the builtin is not
/// called from <meta>. Its caller is the scope of the call
/// (access_context::current) and its call is the location of
/// std::meta::exception (from() and where()).
static const InterpFrame *getMetafunctionFrame(const InterpFrame *F) {
  const InterpFrame *Result = F;
  for (; F && !F->isBottomFrame(); F = F->Caller) {
    const FunctionDecl *FD = F->getCallee();
    if (!FD || !isMetaLibraryFunction(FD))
      break;
    Result = F;
  }
  return Result;
}

/// The frame that called the metafunction a builtin running in \p F serves;
/// null at the bottom of the stack.
static const InterpFrame *getMetafunctionCaller(const InterpFrame *F) {
  const InterpFrame *Meta = getMetafunctionFrame(F);
  const InterpFrame *Caller = Meta ? Meta->Caller : nullptr;
  if (!Caller || Caller->isBottomFrame())
    return nullptr;
  return Caller;
}

TokenInjectionSema *clang::interp::getEffectsHost(const InterpState &S) {
  SemaProxy *SP = S.getSemaProxy();
  if (!SP || S.checkingPotentialConstantExpression() ||
      S.checkingForUndefinedBehavior() || S.SpeculativeEvaluations != 0)
    return nullptr;
  return SP->getTokenInjectionSema();
}

namespace {

class BytecodeMetaContext final : public meta::MetaContext {
  InterpState &S;
  CodePtr OpPC;
  /// The pointer value of each pointer or glvalue argument.
  ArrayRef<Pointer> Ptrs;
  /// __builtin_meta_raw_gather: where writeElement writes, in raw memory.
  uint64_t RawDst = 0;

public:
  void setRawDestination(uint64_t Dst) { RawDst = Dst; }

  BytecodeMetaContext(InterpState &S, CodePtr OpPC, const CallExpr *Call,
                      unsigned BuiltinID, ArrayRef<Pointer> Ptrs)
      : MetaContext(S, Call, BuiltinID, meta::EvaluatorKind::Bytecode), S(S),
        OpPC(OpPC), Ptrs(Ptrs) {}

  bool evaluateNested(const Expr *E, ConstantExprKind Kind,
                      APValue &Result) override {
    return interp::evaluateNested(S, E, Kind, Result);
  }

  bool failReported() override {
    S.ConstexprErroneous = true;
    return MetaContext::failReported();
  }

  bool allocateRaw(uint64_t Bytes, uint64_t &Address) override {
    void *P = interp::allocateRaw(S, getCall(), Bytes);
    Address = uint64_t(uintptr_t(P));
    return P;
  }

  bool readElement(unsigned ArgNo, uint64_t Index, APValue &Result) override {
    const Expr *ArgE = getCall()->getArg(ArgNo);
    QualType ElemTy = ArgE->getType()->getPointeeType();
    OptPrimType ElemT = S.getContext().classify(ElemTy);
    // <meta> reads arrays of scalars and of std::meta::info only.
    assert(ElemT && "an array argument of a meta builtin holds class objects");

    // Pointer plus Index, with the interpreter's own arithmetic and checks.
    using IndexT = PrimConv<PT_Uint64>::T;
    S.Stk.push<Pointer>(Ptrs[ArgNo]);
    S.Stk.push<IndexT>(IndexT::from(Index));
    if (!AddOffset<PT_Uint64>(S, OpPC))
      return false;
    Pointer Elem = S.Stk.pop<Pointer>();
    if (!CheckLoad(S, OpPC, Elem) || !Elem.canDeref(*ElemT))
      return false;
    const ASTContext &ASTCtx = S.getASTContext();
    TYPE_SWITCH(*ElemT, { Result = Elem.load<T>().toAPValue(ASTCtx); });
    return true;
  }

  /// Reads \p Count bytes of the string literal \p P points into; false if
  /// they are not all in it (or it is not of char-sized elements).
  static bool readLiteralBytes(const Pointer &P, uint64_t Count,
                               std::string &Result) {
    const StringLiteral *Lit = P.asStringPointer().getLiteral();
    int64_t B = P.getIndex();
    if (Lit->getCharByteWidth() != 1 || B < 0 ||
        uint64_t(B) + Count > uint64_t(Lit->getLength()) + 1)
      return false;
    StringRef Bytes = Lit->getBytes();
    Result.reserve(Result.size() + Count);
    for (uint64_t I = 0; I != Count; ++I) {
      uint64_t Idx = uint64_t(B) + I;
      Result.push_back(Idx < Bytes.size() ? Bytes[Idx] : '\0');
    }
    return true;
  }

  /// Reads \p Count elements of type \p ElemT of the live array \p P points
  /// into; false, \p Result unchanged, if they are not all in it and
  /// initialized.
  bool readArrayBytes(const Pointer &P, PrimType ElemT, uint64_t Count,
                      std::string &Result) {
    if (!P.isBlockPointer() || !P.isLive() || !P.isArrayElement() ||
        P.isOnePastEnd())
      return false;
    int64_t B = P.getIndex();
    if (B < 0 || uint64_t(B) + Count > P.getNumElems() ||
        !CheckLoad(S, OpPC, P))
      return false;
    PtrView V = P.view();
    size_t Start = Result.size();
    Result.reserve(Start + Count);
    for (uint64_t I = 0; I != Count; ++I) {
      PtrView E = V.atIndex(unsigned(uint64_t(B) + I));
      if (!E.isInitialized()) {
        Result.resize(Start);
        return false;
      }
      if (ElemT == PT_Sint8)
        Result.push_back(char(int8_t(E.deref<PrimConv<PT_Sint8>::T>())));
      else
        Result.push_back(char(uint8_t(E.deref<PrimConv<PT_Uint8>::T>())));
    }
    return true;
  }

  // Strings are read in one go when the whole range is char-sized elements
  // of one string literal or of one live array, all initialized: element by
  // element, each read would build and destroy interpreter pointers. Anything
  // else reads element by element, which diagnoses.
  bool readString(unsigned ArgNo, uint64_t Count,
                  std::string &Result) override {
    if (Count >= 2) {
      QualType ElemTy = getCall()->getArg(ArgNo)->getType()->getPointeeType();
      OptPrimType ElemT = S.getContext().classify(ElemTy);
      const Pointer &P = Ptrs[ArgNo];
      if (ElemT && (*ElemT == PT_Sint8 || *ElemT == PT_Uint8) &&
          (P.isStringPointer() ? readLiteralBytes(P, Count, Result)
                               : readArrayBytes(P, *ElemT, Count, Result)))
        return true;
    }
    return MetaContext::readString(ArgNo, Count, Result);
  }

  // The vector<info> queries write their results into the vector's buffer
  // (or, for __builtin_meta_raw_gather, into raw memory). Only
  // std::meta::info elements are written.
  bool writeElement(unsigned ArgNo, uint64_t Index, const APValue &V) override {
    if (RawDst) {
      assert(V.isReflection() && "raw results are std::meta::info only");
      uint64_t H = S.getRawMemory().handle(V.getReflection());
      std::memcpy(reinterpret_cast<void *>(uintptr_t(RawDst + Index * 8)), &H,
                  sizeof(H));
      return true;
    }
    const Expr *ArgE = getCall()->getArg(ArgNo);
    QualType ElemTy = ArgE->getType()->getPointeeType();
    assert(S.getContext().classify(ElemTy) == PT_Reflect && V.isReflection() &&
           "a meta builtin writes only std::meta::info");

    // Pointer plus Index, then a store, with the interpreter's own checks.
    using IndexT = PrimConv<PT_Uint64>::T;
    S.Stk.push<Pointer>(Ptrs[ArgNo]);
    S.Stk.push<IndexT>(IndexT::from(Index));
    if (!AddOffset<PT_Uint64>(S, OpPC))
      return false;
    S.Stk.push<Reflect>(Reflect(V.getReflection()));
    return StorePop<PT_Reflect>(S, OpPC);
  }

  // The caller of the metafunction (access_context::current).
  const FunctionDecl *getCallingFunction() const override {
    const InterpFrame *Caller = getMetafunctionCaller(S.Current);
    return Caller ? Caller->getCallee() : nullptr;
  }

  const FunctionDecl *getCallerOfCallingFunction() const override {
    const InterpFrame *Caller = getMetafunctionCaller(S.Current);
    if (!Caller || !Caller->Caller || Caller->Caller->isBottomFrame())
      return nullptr;
    return Caller->Caller->getCallee();
  }

  SourceRange getCallingFunctionCallRange() const override {
    const InterpFrame *Caller = getMetafunctionCaller(S.Current);
    return Caller ? Caller->getCallRange() : SourceRange();
  }

  // As the messages of __builtin_constexpr_diag.
  RecoverableErrorMode getRecoverableErrorMode(SourceLocation &Loc) override {
    switch (getReportMode(S, OpPC, /*AtCaller=*/false, Loc)) {
    case ReportMode::Report:
      return RecoverableErrorMode::Report;
    case ReportMode::Silent:
      return RecoverableErrorMode::Silent;
    case ReportMode::NotReporting:
      return RecoverableErrorMode::Fail;
    }
    llvm_unreachable("unknown report mode");
  }

  // queue_injection takes place at the call of the <meta> function.
  SourceRange getMetafunctionCallRange() const override {
    const InterpFrame *Meta = getMetafunctionFrame(S.Current);
    if (Meta && !Meta->isBottomFrame() && Meta->getCallee() &&
        isMetaLibraryFunction(Meta->getCallee()) &&
        Meta->getCallRange().isValid())
      return Meta->getCallRange();
    return getCall()->getSourceRange();
  }

  // The location of the outermost call of the evaluation: where the
  // evaluated expression makes the call.
  SourceLocation getEvaluationLoc() const override {
    const InterpFrame *Outer = nullptr;
    for (const InterpFrame *F = S.Current; F && !F->isBottomFrame();
         F = F->Caller)
      Outer = F;
    if (Outer && Outer->getCallRange().isValid())
      return Outer->getCallRange().getBegin();
    return getCall()->getBeginLoc();
  }

  TokenInjectionSema *getEffectsHost() const override {
    return interp::getEffectsHost(S);
  }
};

} // end anonymous namespace

/// Pushes the integer \p V as a value of type \p QT.
static void pushInteger(InterpState &S, const llvm::APSInt &V, QualType QT,
                        PrimType T) {
  if (T == PT_IntAPS || T == PT_IntAP) {
    unsigned BitWidth = S.getASTContext().getIntWidth(QT);
    if (T == PT_IntAPS) {
      auto R = S.allocAP<IntegralAP<true>>(BitWidth);
      R.copy(V.extOrTrunc(BitWidth));
      S.Stk.push<IntegralAP<true>>(R);
    } else {
      auto R = S.allocAP<IntegralAP<false>>(BitWidth);
      R.copy(V.extOrTrunc(BitWidth));
      S.Stk.push<IntegralAP<false>>(R);
    }
    return;
  }
  if (isSignedType(T)) {
    int64_t I = V.getSExtValue();
    INT_TYPE_SWITCH(T, { S.Stk.push<T>(T::from(I)); });
  } else {
    uint64_t I = V.getZExtValue();
    INT_TYPE_SWITCH(T, { S.Stk.push<T>(T::from(I)); });
  }
}

/// Converts an LValue APValue the core produced into a VM pointer: null
/// pointers, string literals (the static strings of string results) and
/// global variables, optionally with one array index.
static bool pushPointer(InterpState &S, const APValue &V) {
  if (V.isNullPointer()) {
    S.Stk.push<Pointer>();
    return true;
  }
  ArrayRef<APValue::LValuePathEntry> Path;
  if (V.hasLValuePath())
    Path = V.getLValuePath();
  if (Path.size() > 1 || (!V.getLValueOffset().isZero() && Path.empty()))
    return false;
  uint64_t Index = Path.empty() ? 0 : Path[0].getAsArrayIndex();

  APValue::LValueBase Base = V.getLValueBase();
  if (const Expr *E = Base.dyn_cast<const Expr *>()) {
    if (!isa<StringLiteral>(E))
      return false;
    Pointer Str(E, S.newStringID());
    if (Path.empty()) {
      S.Stk.push<Pointer>(Str);
      return true;
    }
    unsigned CharWidth = cast<StringLiteral>(E)->getCharByteWidth();
    S.Stk.push<Pointer>(Str.asStringPointer().decay(), Index * CharWidth);
    return true;
  }
  if (const ValueDecl *VD = Base.dyn_cast<const ValueDecl *>()) {
    UnsignedOrNone Idx = S.P.getGlobal(VD);
    if (!Idx)
      return false;
    Pointer P = S.P.getPtrGlobal(*Idx);
    if (!Path.empty())
      P = P.atIndex(Index);
    S.Stk.push<Pointer>(P);
    return true;
  }
  return false;
}

static bool pushLValue(InterpState &S, CodePtr OpPC, const APValue &V,
                       SourceLocation Loc);

//===----------------------------------------------------------------------===//
// Metafunction errors thrown as std::meta::exception (P3560)
//===----------------------------------------------------------------------===//

/// The thrower <meta> provides for the metafunction errors:
///   namespace std::meta {
///   consteval void __throw_meta_exception(const char8_t *what, size_t len,
///                                         info from
///                                         [, const source_location::__impl
///                                            *where]);
///   }
/// which throws std::meta::exception(u8string_view(what, len), from[, where])
/// (where only with a standard library that has source_location). Null if it
/// is not declared with that signature or has no definition.
static const FunctionDecl *findMetaExceptionThrower(ASTContext &C) {
  auto FindNamespace = [&](const DeclContext *DC,
                           StringRef Name) -> const NamespaceDecl * {
    for (const NamedDecl *ND : DC->lookup(&C.Idents.get(Name)))
      if (const auto *NS = dyn_cast<NamespaceDecl>(ND))
        return NS;
    return nullptr;
  };
  const NamespaceDecl *Std = FindNamespace(C.getTranslationUnitDecl(), "std");
  const NamespaceDecl *Meta = Std ? FindNamespace(Std, "meta") : nullptr;
  if (!Meta)
    return nullptr;
  for (const NamedDecl *ND :
       Meta->lookup(&C.Idents.get("__throw_meta_exception"))) {
    const auto *FD = dyn_cast<FunctionDecl>(ND);
    if (!FD || FD->getNumParams() < 3 || FD->getNumParams() > 4)
      continue;
    QualType What = FD->getParamDecl(0)->getType();
    if (!What->isPointerType() || !What->getPointeeType()->isChar8Type() ||
        !FD->getParamDecl(1)->getType()->isIntegerType() ||
        !FD->getParamDecl(2)->getType()->isMetaInfoType() ||
        (FD->getNumParams() == 4 &&
         !FD->getParamDecl(3)->getType()->getPointeeCXXRecordDecl()))
      continue;
    const FunctionDecl *Def = nullptr;
    if (FD->hasBody(Def))
      return Def;
  }
  return nullptr;
}

/// The what() of the error \p Failure of a call of \p Metafunction: the text
/// <meta> gives the error, or the text of the note it would otherwise be.
static SmallString<128> metaExceptionWhat(ASTContext &C,
                                          const FunctionDecl *Metafunction,
                                          const PartialDiagnostic &Failure) {
  SmallString<128> What;
  if (std::optional<StringRef> Text =
          meta::getMetaExceptionText(Metafunction, Failure))
    What = *Text;
  else
    Failure.EmitToString(C.getDiagnostics(), What);
  return What;
}

/// The from() of an error in the call that frame \p Meta runs: the function
/// called, its template for a specialization.
static ReflectionValue metaExceptionFrom(ASTContext &C,
                                         const InterpFrame *Meta) {
  const FunctionDecl *FD = Meta->getCallee();
  if (!FD)
    return ReflectionValue();
  if (const FunctionTemplateDecl *FTD = FD->getPrimaryTemplate())
    return makeDeclReflection(C, FTD);
  return makeDeclReflection(C, FD);
}

/// Pushes where(): what source_location::current() gives at the call that
/// frame \p Meta runs, in the function that contains the call; \p WhereTy is
/// the thrower's parameter type.
static bool pushMetaExceptionWhere(InterpState &S, CodePtr OpPC,
                                   const InterpFrame *Meta, QualType WhereTy) {
  ASTContext &C = S.getASTContext();
  SourceLocation Loc = Meta->isBottomFrame() ? S.Current->getLocation(OpPC)
                                             : Meta->getCallRange().getBegin();
  const InterpFrame *Caller = Meta->isBottomFrame() ? nullptr : Meta->Caller;
  const FunctionDecl *CallerFD =
      Caller && !Caller->isBottomFrame() ? Caller->getCallee() : nullptr;
  DeclContext *DC =
      CallerFD
          ? static_cast<DeclContext *>(const_cast<FunctionDecl *>(CallerFD))
          : C.getTranslationUnitDecl();
  auto *Where = new (C) SourceLocExpr(C, SourceLocIdentKind::SourceLocStruct,
                                      WhereTy.getCanonicalType(), Loc, Loc, DC);
  APValue WhereV;
  return evaluateNested(S, Where, ConstantExprKind::Normal, WhereV) &&
         pushLValue(S, OpPC, WhereV, Loc);
}

/// Throws the error \p Failure of the metafunction call through the thrower:
/// what() is the text of the note the error would otherwise be, from() the
/// metafunction the program called (its template for a specialization) and
/// where() the location of that call. The call epilog the compiler emits
/// after a metafunction builtin then unwinds. Without a thrower the error
/// stays the note.
static bool throwMetaFailure(InterpState &S, CodePtr OpPC,
                             meta::MetaContext &MetaCtx,
                             const PartialDiagnostic &Failure) {
  ASTContext &C = MetaCtx.getASTContext();
  const FunctionDecl *Thrower = findMetaExceptionThrower(C);
  const Function *Func =
      Thrower ? S.getContext().getOrCreateFunction(Thrower) : nullptr;
  QualType LenTy = Thrower ? Thrower->getParamDecl(1)->getType() : QualType();
  OptPrimType LenT = Thrower ? S.getContext().classify(LenTy) : std::nullopt;
  if (!Func || !LenT) {
    MetaCtx.reportThrownFailure();
    return false;
  }

  const InterpFrame *Meta = getMetafunctionFrame(S.Current);
  const FunctionDecl *Metafunction = Meta->getCallee();
  if (Metafunction && !isMetaLibraryFunction(Metafunction))
    Metafunction = nullptr;
  SmallString<128> What = metaExceptionWhat(C, Metafunction, Failure);
  if (!pushPointer(S, MetaCtx.makeStaticString(What, C.Char8Ty)))
    return false;
  pushInteger(S, llvm::APSInt::getUnsigned(What.size()), LenTy, *LenT);
  S.Stk.push<Reflect>(Reflect(metaExceptionFrom(C, Meta)));
  if (Thrower->getNumParams() == 4 &&
      !pushMetaExceptionWhere(S, OpPC, Meta,
                              Thrower->getParamDecl(3)->getType()))
    return false;
  if (!Call(S, OpPC, Func, 0))
    return false;
  return S.ThrownValue && S.ThrownValue->Active && !S.ThrownValue->Caught;
}

namespace {
/// How a call of the metafunction core ended.
enum class CoreOutcome {
  /// With a value.
  Value,
  /// With a std::meta::exception, thrown.
  Thrown,
  /// With an error.
  Failed
};
} // namespace

/// Runs the metafunction core for \p BuiltinID; a failure the core throws is
/// thrown as std::meta::exception.
static CoreOutcome runMetaCore(InterpState &S, CodePtr OpPC, unsigned BuiltinID,
                               BytecodeMetaContext &MetaCtx,
                               ArrayRef<meta::MetaArg> Args, APValue &Result) {
  // With C++26 exceptions, errors are thrown as std::meta::exception.
  if (S.getContext().ExceptionsEnabled &&
      !S.checkingPotentialConstantExpression())
    MetaCtx.setThrowFailures();
  bool Ok;
  {
    // The core may call into Sema, whose evaluations (of template arguments,
    // of initializers it instantiates) start new evaluation IDs on this
    // Context without restoring them; this evaluation's later allocations
    // must keep its own ID.
    EvalIDScope Scope(S.getContext());
    Ok = meta::evaluate(BuiltinID, MetaCtx, Args, Result);
  }
  if (Ok)
    return CoreOutcome::Value;
  if (const PartialDiagnostic *Failure = MetaCtx.getThrownFailure();
      Failure && throwMetaFailure(S, OpPC, MetaCtx, *Failure))
    return CoreOutcome::Thrown;
  return CoreOutcome::Failed;
}

/// Pushes \p V, the value the core produced for a result of type \p QT whose
/// primitive type is \p T. One case per primitive type and no default, so a
/// new primitive type has to say how its values are pushed (-Wswitch).
/// \returns false for a value of a shape not representable here.
static bool pushPrimitive(InterpState &S, CodePtr OpPC, PrimType T,
                          const APValue &V, QualType QT, SourceLocation Loc) {
  switch (T) {
  case PT_Sint8:
  case PT_Uint8:
  case PT_Sint16:
  case PT_Uint16:
  case PT_Sint32:
  case PT_Uint32:
  case PT_Sint64:
  case PT_Uint64:
  case PT_IntAP:
  case PT_IntAPS:
    if (!V.isInt())
      return false;
    pushInteger(S, V.getInt(), QT, T);
    return true;
  case PT_Bool:
    if (!V.isInt())
      return false;
    S.Stk.push<Boolean>(Boolean::from(V.getInt().getBoolValue()));
    return true;
  case PT_FixedPoint: {
    if (!V.isFixedPoint())
      return false;
    llvm::APFixedPoint F = V.getFixedPoint();
    S.Stk.push<FixedPoint>(FixedPoint(std::move(F)));
    return true;
  }
  case PT_Float: {
    if (!V.isFloat())
      return false;
    Floating F = S.allocFloat(V.getFloat().getSemantics());
    F.copy(V.getFloat());
    S.Stk.push<Floating>(F);
    return true;
  }
  case PT_Ptr:
    return pushLValue(S, OpPC, V, Loc);
  case PT_MemberPtr:
    // extract of a pointer to member, with its path as the compiler emits a
    // constant one (Compiler::visitAPValue).
    if (!V.isMemberPointer())
      return false;
    S.Stk.push<MemberPointer>(MemberPointer(V.getMemberPointerDecl()));
    for (const CXXRecordDecl *Entry : V.getMemberPointerPath())
      if (!CopyMemberPtrPath(S, Entry, V.isMemberPointerToDerivedMember()))
        return false;
    return true;
  case PT_Reflect:
    if (!V.isReflection())
      return false;
    S.Stk.push<Reflect>(Reflect(V.getReflection()));
    return true;
  }
  llvm_unreachable("unknown primitive type");
}

/// Pops the arguments of \p Call (pushed left to right) into \p Values, and
/// the pointer values of pointer and glvalue arguments into \p Ptrs. Glvalues
/// and pointers arrive as pointers; class prvalues as pointers to their
/// temporaries.
static bool popMetaArguments(InterpState &S, const CallExpr *Call,
                             MutableArrayRef<APValue> Values,
                             MutableArrayRef<Pointer> Ptrs) {
  const ASTContext &ASTCtx = S.getASTContext();
  const Context &Ctx = S.getContext();
  for (unsigned I = Call->getNumArgs(); I-- != 0;) {
    const Expr *Arg = Call->getArg(I);
    OptPrimType T = Ctx.classify(Arg);
    if (!T) {
      Ptrs[I] = S.Stk.pop<Pointer>();
      std::optional<APValue> RV = Ptrs[I].toRValue(Ctx, Arg->getType());
      if (!RV)
        return false;
      Values[I] = std::move(*RV);
    } else if (*T == PT_Ptr) {
      Ptrs[I] = S.Stk.pop<Pointer>();
      Values[I] = Ptrs[I].toAPValue(ASTCtx);
    } else {
      TYPE_SWITCH(*T, { Values[I] = S.Stk.pop<T>().toAPValue(ASTCtx); });
    }
  }
  return true;
}

bool clang::interp::InterpretMetaBuiltin(InterpState &S, CodePtr OpPC,
                                         const CallExpr *Call,
                                         unsigned BuiltinID) {
  const ASTContext &ASTCtx = S.getASTContext();
  llvm::TimeTraceScope Trace(
      "MetaBuiltin", [&] { return ASTCtx.BuiltinInfo.getName(BuiltinID); });

  unsigned NumArgs = Call->getNumArgs();
  SmallVector<APValue, 4> Values(NumArgs);
  SmallVector<Pointer, 4> Ptrs(NumArgs);
  if (!popMetaArguments(S, Call, Values, Ptrs))
    return false;
  SmallVector<meta::MetaArg, 4> Args;
  Args.reserve(NumArgs);
  for (unsigned I = 0; I != NumArgs; ++I)
    Args.emplace_back(Call->getArg(I), std::move(Values[I]));

  BytecodeMetaContext MetaCtx(S, OpPC, Call, BuiltinID, Ptrs);
  APValue Result;
  if (CoreOutcome Outcome =
          runMetaCore(S, OpPC, BuiltinID, MetaCtx, Args, Result);
      Outcome != CoreOutcome::Value)
    return Outcome == CoreOutcome::Thrown;

  QualType RT = Call->getType();
  if (RT->isVoidType())
    return true;
  OptPrimType RetT = S.getContext().classify(Call);
  if (!RetT || !pushPrimitive(S, OpPC, *RetT, Result, RT, Call->getExprLoc())) {
    // Class and array results and other shapes are not converted yet.
    MetaCtx.fail(diag::note_meta_unsupported_result)
        << RT << MetaCtx.getBuiltinName() << 1;
    return false;
  }
  return true;
}

bool clang::interp::InterpretRawGather(InterpState &S, CodePtr OpPC,
                                       const CallExpr *Call) {
  const ASTContext &ASTCtx = S.getASTContext();
  const Context &Ctx = S.getContext();
  auto PopInt = [&](unsigned I) {
    uint64_t R = 0;
    INT_TYPE_SWITCH(*Ctx.classify(Call->getArg(I)->getType()),
                    { R = static_cast<uint64_t>(S.Stk.pop<T>()); });
    return R;
  };
  APValue Designating = S.Stk.pop<Reflect>().toAPValue(ASTCtx);
  APValue Scope = S.Stk.pop<Reflect>().toAPValue(ASTCtx);
  uint64_t Query = PopInt(3);
  APValue R = S.Stk.pop<Reflect>().toAPValue(ASTCtx);
  uint64_t Capacity = PopInt(1);
  uint64_t Dst = PopInt(0);

  // members_gather(dst, capacity, r, query, scope, designating_class), once
  // for the count and, if it fits, once more writing to raw memory.
  QualType SizeTy = Call->getArg(1)->getType();
  auto Run = [&](uint64_t RawDst, uint64_t Cap, uint64_t &Count) {
    SmallVector<meta::MetaArg, 6> Args;
    Args.emplace_back(Call->getArg(0),
                      RawDst ? APValue(llvm::APSInt(llvm::APInt(64, RawDst),
                                                    /*isUnsigned=*/true))
                             : APValue(APValue::LValueBase(), CharUnits::Zero(),
                                       APValue::NoLValuePath(),
                                       /*IsNullPtr=*/true));
    Args.emplace_back(Call->getArg(1),
                      APValue(ASTCtx.MakeIntValue(Cap, SizeTy)));
    Args.emplace_back(Call->getArg(2), R);
    Args.emplace_back(Call->getArg(3), APValue(ASTCtx.MakeIntValue(
                                           Query, Call->getArg(3)->getType())));
    Args.emplace_back(Call->getArg(4), Scope);
    Args.emplace_back(Call->getArg(5), Designating);
    SmallVector<Pointer, 6> Ptrs(6);
    unsigned ID = Builtin::BI__builtin_meta_members_gather;
    BytecodeMetaContext MetaCtx(S, OpPC, Call, ID, Ptrs);
    MetaCtx.setRawDestination(RawDst);
    APValue Result;
    CoreOutcome Outcome = runMetaCore(S, OpPC, ID, MetaCtx, Args, Result);
    if (Outcome == CoreOutcome::Value)
      Count = Result.getInt().getZExtValue();
    return Outcome != CoreOutcome::Failed;
  };

  uint64_t Count = 0;
  if (!Run(0, 0, Count))
    return false;
  if (Dst && Count != 0 && Count <= Capacity && !Run(Dst, Count, Count))
    return false;
  INT_TYPE_SWITCH(*Ctx.classify(Call->getType()),
                  { S.Stk.push<T>(T::from(Count)); });
  return true;
}

//===----------------------------------------------------------------------===//
// Class values (APValue <-> Pointer)
//===----------------------------------------------------------------------===//

/// The global of the complete object \p Base (a variable \p VD or the
/// expression \p E) of an lvalue. A variable or template parameter object
/// the program has not created or initialized yet is created by a nested
/// evaluation of an expression designating it, as the compiler does for a
/// reference to it. False if that evaluation fails.
static bool completeObjectGlobal(InterpState &S, APValue::LValueBase Base,
                                 const ValueDecl *VD, const Expr *E,
                                 SourceLocation Loc, UnsignedOrNone &Index) {
  auto Lookup = [&]() { return VD ? S.P.getGlobal(VD) : S.P.getGlobal(E); };
  Index = Lookup();
  if (!VD || (Index && S.P.isGlobalInitialized(*Index)))
    return true;
  ASTContext &AC = S.getASTContext();
  auto *OVE = new (AC) OpaqueValueExpr(Loc, VD->getType(), VK_LValue);
  APValue BaseLV(Base, CharUnits::Zero(), ArrayRef<APValue::LValuePathEntry>(),
                 /*OnePastTheEnd=*/false);
  APValue Ignored;
  if (!evaluateNested(S, ConstantExpr::Create(AC, OVE, BaseLV),
                      ConstantExprKind::Normal, Ignored))
    return false;
  Index = Lookup();
  return true;
}

/// Walks the pointer on top of the stack, to an object of type \p T, along
/// \p Path with the interpreter's own operations.
static bool walkPointerPath(InterpState &S, CodePtr OpPC, QualType T,
                            ArrayRef<APValue::LValuePathEntry> Path) {
  for (const APValue::LValuePathEntry &Entry : Path) {
    if (const ArrayType *AT = T->getAsArrayTypeUnsafe()) {
      using IndexT = PrimConv<PT_Uint64>::T;
      S.Stk.push<IndexT>(IndexT::from(Entry.getAsArrayIndex()));
      if (!ArrayElemPtrPop<PT_Uint64>(S, OpPC))
        return false;
      T = AT->getElementType();
      continue;
    }
    const RecordDecl *RD = T->getAsRecordDecl();
    const Record *R = RD ? S.getContext().getRecord(RD) : nullptr;
    if (!R)
      return false;
    const Decl *D = Entry.getAsBaseOrMember().getPointer();
    if (const auto *FD = dyn_cast<FieldDecl>(D)) {
      const Record::Field *F = R->getField(FD);
      if (!F || !GetPtrFieldPop(S, OpPC, F->Offset))
        return false;
      T = FD->getType();
      continue;
    }
    const auto *BD = cast<CXXRecordDecl>(D);
    if (const Record::Base *B = R->getBaseOrNull(BD)) {
      if (!GetPtrBasePop(S, OpPC, B->Offset, /*NullOK=*/false))
        return false;
    } else if (!GetPtrVirtBasePop(S, OpPC, BD)) {
      return false;
    }
    T = S.getASTContext().getCanonicalTagType(BD);
  }
  return true;
}

/// Pushes the VM pointer for the lvalue \p V the core produced (pointer and
/// reference results, extract): null, a string literal, a function, or an
/// object of static storage duration (a variable, a template parameter
/// object, a lifetime-extended temporary) with a path into its subobjects.
static bool pushLValue(InterpState &S, CodePtr OpPC, const APValue &V,
                       SourceLocation Loc) {
  if (V.isNullPointer()) {
    S.Stk.push<Pointer>();
    return true;
  }
  APValue::LValueBase Base = V.getLValueBase();
  const auto *E = Base.dyn_cast<const Expr *>();
  if (isa_and_present<StringLiteral>(E))
    return pushPointer(S, V);
  if (!V.hasLValuePath())
    return false;
  const ValueDecl *VD = Base.dyn_cast<const ValueDecl *>();
  if (const auto *FD = dyn_cast_if_present<FunctionDecl>(VD)) {
    const Function *F = S.getContext().getOrCreateFunction(FD);
    if (!F || !V.getLValuePath().empty())
      return false;
    S.Stk.push<Pointer>(F);
    return true;
  }
  if (!VD && !E)
    return false;

  UnsignedOrNone Index = std::nullopt;
  if (!completeObjectGlobal(S, Base, VD, E, Loc, Index))
    return false;
  if (!Index) {
    // A variable the compiler does not evaluate (one not usable in constant
    // expressions, e.g. a non-const global) is referred to through an opaque
    // pointer (Compiler::visitDeclRef, emitDummyPtr); extract designates it
    // the same way, so the result compares equal to its address.
    if (VD && V.getLValuePath().empty() && !V.isLValueOnePastTheEnd()) {
      S.Stk.push<Pointer>(DeclOrExpr(VD));
      return true;
    }
    return false;
  }
  S.Stk.push<Pointer>(S.P.getPtrGlobal(*Index));
  return walkPointerPath(S, OpPC, VD ? VD->getType() : E->getType(),
                         V.getLValuePath());
}

//===----------------------------------------------------------------------===//
// Evaluations nested in a running evaluation
//===----------------------------------------------------------------------===//

/// The number of evaluations started by evaluateNested that are running on
/// this thread.
static thread_local unsigned NestedEvaluationDepth = 0;
static constexpr unsigned MaxNestedEvaluationDepth = 32;

bool clang::interp::evaluateNested(InterpState &Parent, const Expr *E,
                                   ConstantExprKind Kind, APValue &Result) {
  // The value of a nested evaluation is unknowable while checking whether a
  // function can be a constant expression at all.
  if (Parent.checkingPotentialConstantExpression())
    return false;
  if (NestedEvaluationDepth >= MaxNestedEvaluationDepth) {
    Parent.FFDiag(E, diag::note_constexpr_depth_limit_exceeded)
        << MaxNestedEvaluationDepth;
    return false;
  }

  // The nested evaluation may request effects and Sema services only if the
  // parent may.
  SemaProxy *SP = Parent.getSemaProxy();
  if (Parent.checkingForUndefinedBehavior() ||
      Parent.SpeculativeEvaluations != 0)
    SP = nullptr;

  // Its notes, with its own call stack, become the parent's.
  Expr::EvalStatus Status;
  Status.Diag = Parent.getEvalStatus().Diag;
  EvalSettings Settings(EvaluationMode::ConstantExpression, Status, SP, Kind);
  Settings.InConstantContext = true;

  // A journal frame of its own: on success its effects join the parent's
  // frame (and are undone if the parent fails later); on failure they are
  // undone at once, since the caller may handle the failure and go on.
  TokenInjectionSema *Effects = SP ? SP->getTokenInjectionSema() : nullptr;
  unsigned EffectFrame = Effects ? Effects->openNestedFrame() : 0;

  Context &Ctx = Parent.getContext();
  bool Ok;
  {
    // Context::evaluate starts a new evaluation ID and does not restore the
    // old one; the parent's allocations after this point must keep the
    // parent's ID (operator new and AllocException use Ctx.getEvalID(), and
    // SaveException asserts that it equals the parent's).
    EvalIDScope Scope(Ctx);
    ++NestedEvaluationDepth;
    Ok = Ctx.evaluate(Settings, E, Result);
    --NestedEvaluationDepth;
  }
  if (Effects)
    Effects->closeNestedFrame(EffectFrame, Ok);
  // Undefined behaviour of a nested evaluation that failed is reported by
  // its failure, which the caller may handle and go on (the parent is then
  // still a constant expression); copying the flag would make the parent
  // fail without a note.
  if (Ok && Status.HasUndefinedBehavior)
    Parent.getEvalStatus().HasUndefinedBehavior = true;
  return Ok;
}

/// The expression __builtin_ti_test_generic2 evaluates for the declaration
/// \p D: the initializer of a variable, or a call D() of a function without
/// parameters, built here (the nodes stay in the ASTContext). Null for
/// anything else.
static const Expr *testHookExpr(ASTContext &AC, const Decl *D,
                                SourceLocation Loc) {
  if (const auto *VD = dyn_cast_if_present<VarDecl>(D))
    return VD->getAnyInitializer();
  const auto *FD = dyn_cast_if_present<FunctionDecl>(D);
  if (!FD || FD->getNumParams() != 0 || isa<CXXMethodDecl>(FD))
    return nullptr;
  auto *F = const_cast<FunctionDecl *>(FD);
  auto *Ref =
      DeclRefExpr::Create(AC, NestedNameSpecifierLoc(), SourceLocation(), F,
                          /*RefersToEnclosingVariableOrCapture=*/false, Loc,
                          F->getType(), VK_LValue);
  auto *Fn = ImplicitCastExpr::Create(AC, AC.getPointerType(F->getType()),
                                      CK_FunctionToPointerDecay, Ref, nullptr,
                                      VK_PRValue, FPOptionsOverride());
  return CallExpr::Create(AC, Fn, {}, F->getCallResultType(),
                          Expr::getValueKindForType(F->getReturnType()), Loc,
                          FPOptionsOverride());
}

/// int __builtin_ti_test_generic2(^^e [, fallback]) (-fti-test-hooks):
/// evaluates, as an evaluation nested in this one, the initializer of the
/// variable e, or a call e() of the function e without parameters. If the
/// nested evaluation fails and \p fallback is given, the hook gives fallback
/// and drops the nested evaluation's notes: a caller that handles the
/// failure and goes on.
bool clang::interp::interpretNestedEvaluationTestHook(InterpState &S,
                                                      CodePtr OpPC,
                                                      const CallExpr *Call) {
  std::optional<llvm::APSInt> Fallback;
  if (Call->getNumArgs() == 2) {
    PrimType FT = *S.getContext().classify(Call->getArg(1));
    INT_TYPE_SWITCH(FT, { Fallback = S.Stk.pop<T>().toAPSInt(); });
  }
  ReflectionValue R = S.Stk.pop<Reflect>().getValue();
  const Expr *E =
      testHookExpr(S.getASTContext(), R.isDeclaration() ? R.getDecl() : nullptr,
                   Call->getExprLoc());
  if (!E) {
    S.FFDiag(Call, diag::note_ti_test_hook)
        << "generic2 takes a reflection of a variable with an initializer or "
           "of a function without parameters";
    return false;
  }
  SmallVectorImpl<PartialDiagnosticAt> *Notes = S.getEvalStatus().Diag;
  size_t NotesBefore = Notes ? Notes->size() : 0;
  APValue Value;
  if (!evaluateNested(S, E, ConstantExprKind::Normal, Value)) {
    if (!Fallback)
      return false;
    if (Notes)
      Notes->truncate(NotesBefore);
    Value = APValue(*Fallback);
  }
  OptPrimType RetT = S.getContext().classify(Call);
  if (!Value.isInt() || !RetT || !isIntegerType(*RetT)) {
    S.FFDiag(Call, diag::note_ti_test_hook)
        << "generic2 evaluates to an integer";
    return false;
  }
  pushInteger(S, Value.getInt(), Call->getType(), *RetT);
  return true;
}
