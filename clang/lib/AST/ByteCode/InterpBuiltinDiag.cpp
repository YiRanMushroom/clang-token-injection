//===--- InterpBuiltinDiag.cpp - __builtin_constexpr_diag in the VM -------===//
//
// Copyright 2026 Jump Trading LLC
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// __builtin_constexpr_diag (P2758) on the bytecode interpreter.
//
// Adapted from brevzin/llvm-project@386ef2ef and @b451ec14 (branch
// compiler-explorer/barry; clang/lib/AST/ExprConstant.cpp,
// EvaluateBuiltinConstexprDiag and readConstexprDiagString), which
// implement it in the classic evaluator: when to report, where, and the
// erroneous end of the evaluation. Ours: the bytecode interpreter, the
// three-argument form (string literals or objects with data() and size(),
// called here) and kind | 16 (report at the caller's call).
//
//===----------------------------------------------------------------------===//

#include "InterpBuiltinDiag.h"
#include "Context.h"
#include "Interp.h"
#include "InterpState.h"
#include "PrimType.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/Expr.h"
#include "clang/Basic/CharInfo.h"
#include "clang/Basic/SourceManager.h"
#include "llvm/ADT/SmallString.h"

using namespace clang;
using namespace clang::interp;

namespace {

/// Pops an integer of type \p T into \p Out.
bool popInteger(InterpState &S, QualType T, uint64_t &Out, bool &Negative) {
  OptPrimType PT = S.getContext().classify(T);
  if (!PT)
    return false;
  INT_TYPE_SWITCH(*PT, {
    const auto &Val = S.Stk.pop<T>();
    if (!Val.isNumber())
      return false;
    llvm::APSInt I = Val.toAPSInt();
    Negative = I.isNegative();
    Out = Negative ? 0 : I.getZExtValue();
    return true;
  });
}

/// Appends \p N characters (char or char8_t) at \p P to \p Out; with
/// \p UntilNul, the characters up to a NUL instead (a string literal).
bool readChars(const Pointer &P, uint64_t N, bool UntilNul,
               SmallVectorImpl<char> &Out) {
  if (P.isStringPointer()) {
    const StringLiteral *Lit = P.asStringPointer().getLiteral();
    int64_t Off = P.getByteOffset();
    if (Lit->getCharByteWidth() != 1 || Off < 0 ||
        static_cast<uint64_t>(Off) > Lit->getByteLength())
      return false;
    StringRef Rest = Lit->getBytes().substr(Off);
    if (UntilNul)
      Rest = Rest.substr(0, Rest.find('\0'));
    else if (N > Rest.size())
      return false;
    else
      Rest = Rest.substr(0, N);
    Out.append(Rest.begin(), Rest.end());
    return true;
  }
  if (!UntilNul && N == 0)
    return true;
  if (!P.isBlockPointer() || !P.isLive() || P.isDummy() ||
      !P.getFieldDesc()->isPrimitiveArray())
    return false;
  PrimType ElemT = P.getFieldDesc()->getPrimType();
  if (ElemT != PT_Sint8 && ElemT != PT_Uint8)
    return false;
  uint64_t End = P.getNumElems();
  if (!UntilNul && P.getIndex() + N > End)
    return false;
  if (!UntilNul)
    End = P.getIndex() + N;
  for (uint64_t I = P.getIndex(); I < End; ++I) {
    Pointer Elem = P.atIndex(I);
    if (!Elem.isInitialized())
      return false;
    char C;
    FIXED_SIZE_INT_TYPE_SWITCH(ElemT, {
      C = static_cast<char>(static_cast<uint32_t>(Elem.deref<T>()));
    });
    if (UntilNul && C == 0)
      return true;
    Out.push_back(C);
  }
  return !UntilNul;
}

/// The non-static member function \p Name of \p RD or of a base, callable
/// with no arguments.
const CXXMethodDecl *findNullaryMember(const CXXRecordDecl *RD,
                                       StringRef Name) {
  if (!RD || !RD->hasDefinition())
    return nullptr;
  RD = RD->getDefinition();
  for (const NamedDecl *ND :
       RD->lookup(&RD->getASTContext().Idents.get(Name))) {
    const auto *MD = dyn_cast<CXXMethodDecl>(ND->getUnderlyingDecl());
    if (MD && !MD->isStatic() && MD->getMinRequiredArguments() == 0)
      return MD;
  }
  for (const CXXBaseSpecifier &B : RD->bases())
    if (const CXXMethodDecl *MD =
            findNullaryMember(B.getType()->getAsCXXRecordDecl(), Name))
      return MD;
  return nullptr;
}

/// Calls the member function \p MD on \p This; its result is left on the
/// stack.
bool callMember(InterpState &S, CodePtr OpPC, const CXXMethodDecl *MD,
                const Pointer &This) {
  const Function *Func = S.getContext().getOrCreateFunction(MD);
  if (!Func || !Func->hasThisPointer())
    return false;
  S.Stk.push<Pointer>(This);
  return Func->isVirtual() ? CallVirt(S, OpPC, Func, 0)
                           : Call(S, OpPC, Func, 0);
}

/// Reads the string of an argument \p Arg of the three-argument form, whose
/// value \p P is the decayed string literal or the object with data() and
/// size().
bool readString(InterpState &S, CodePtr OpPC, const Expr *Arg, const Pointer &P,
                SmallVectorImpl<char> &Out) {
  const CXXRecordDecl *RD = Arg->getType()->getAsCXXRecordDecl();
  if (!RD)
    return readChars(P, 0, /*UntilNul=*/true, Out);
  const CXXMethodDecl *Data = findNullaryMember(RD, "data");
  const CXXMethodDecl *Size = findNullaryMember(RD, "size");
  if (!Data || !Size)
    return false;
  if (!callMember(S, OpPC, Size, P))
    return false;
  uint64_t N;
  bool Negative;
  if (!popInteger(S, Size->getReturnType(), N, Negative) || Negative)
    return false;
  if (!callMember(S, OpPC, Data, P))
    return false;
  Pointer Str = S.Stk.pop<Pointer>();
  return readChars(Str, N, /*UntilNul=*/false, Out);
}

} // namespace

ReportMode clang::interp::getReportMode(InterpState &S, CodePtr OpPC,
                                        bool AtCaller, SourceLocation &Loc) {
  if (S.checkingPotentialConstantExpression())
    return ReportMode::Silent;
  if (!S.inConstantContext() || !S.diagnosing())
    return ReportMode::NotReporting;

  const SourceManager &SM = S.getASTContext().getSourceManager();
  const InterpFrame *F = S.Current;
  Loc = F->getLocation(OpPC);
  auto Up = [&] {
    if (!F || F->isBottomFrame())
      return false;
    Loc = F->getCallRange().getBegin();
    F = static_cast<const InterpFrame *>(F->getCaller());
    return true;
  };
  if (AtCaller)
    Up();
  // The library's code: a system header, and the body native_consteval
  // gives a function (its call of std::meta::__native_call), which is at
  // the function's declaration.
  auto InLibrary = [&] {
    if (SM.isInSystemHeader(Loc))
      return true;
    const FunctionDecl *FD = F ? F->getCallee() : nullptr;
    const auto *A = FD ? FD->getAttr<TINativeAttr>() : nullptr;
    return A && !A->getImplementation();
  };
  while (Loc.isValid() && InLibrary() && Up())
    ;
  return ReportMode::Report;
}

/// The arguments of a call of __builtin_constexpr_diag, popped (pushed left
/// to right): (kind, tag, tag size, message, message size) or the
/// three-argument form (kind, tag, message).
static bool popDiagArgs(InterpState &S, CodePtr OpPC, const CallExpr *Call,
                        uint64_t &Kind, bool &Negative,
                        SmallVectorImpl<char> &Tag,
                        SmallVectorImpl<char> &Msg) {
  if (Call->getNumArgs() == 5) {
    uint64_t TagLen, MsgLen;
    bool NegTag, NegMsg;
    if (!popInteger(S, Call->getArg(4)->getType(), MsgLen, NegMsg))
      return false;
    Pointer MsgPtr = S.Stk.pop<Pointer>();
    if (!popInteger(S, Call->getArg(2)->getType(), TagLen, NegTag))
      return false;
    Pointer TagPtr = S.Stk.pop<Pointer>();
    if (!popInteger(S, Call->getArg(0)->getType(), Kind, Negative))
      return false;
    if (NegTag || NegMsg ||
        !readChars(TagPtr, TagLen, /*UntilNul=*/false, Tag) ||
        !readChars(MsgPtr, MsgLen, /*UntilNul=*/false, Msg)) {
      S.FFDiag(Call);
      return false;
    }
    return true;
  }
  assert(Call->getNumArgs() == 3 && "Sema checks the arity");
  Pointer MsgObj = S.Stk.pop<Pointer>();
  Pointer TagObj = S.Stk.pop<Pointer>();
  if (!popInteger(S, Call->getArg(0)->getType(), Kind, Negative))
    return false;
  if (!readString(S, OpPC, Call->getArg(1), TagObj, Tag) ||
      !readString(S, OpPC, Call->getArg(2), MsgObj, Msg)) {
    if (!S.ThrownValue)
      S.FFDiag(Call);
    return false;
  }
  return true;
}

/// Whether the kind and the tag are valid; diagnoses them if not.
///
/// kind: 0 print, 1 warning, 2 error that ends the evaluation
/// (consteval_error_str), 3 error that returns (constexpr_error_str);
/// | 16: at the caller's call; | 32: <meta>'s and gtl's own: the text as the
/// message, an error (2, 3) or a note to it (0), and kind 2 with no text
/// ends the evaluation at an error reported already.
static bool checkKindAndTag(InterpState &S, const CallExpr *Call, uint64_t Kind,
                            bool Negative, StringRef Tag) {
  if (Negative || (Kind & 15) > 3 || (Kind & ~uint64_t(63)) != 0) {
    S.FFDiag(Call, diag::note_constexpr_diag_bad_kind)
        << (Negative ? -1 : static_cast<int>(std::min<uint64_t>(Kind, 1000)));
    return false;
  }
  for (char C : Tag)
    if (!isAsciiIdentifierContinue(C) && C != '-' && C != '=') {
      S.FFDiag(Call, diag::note_constexpr_diag_bad_tag);
      return false;
    }
  return true;
}

/// Ends the evaluation at an error reported already.
static bool endErroneous(InterpState &S, const CallExpr *Call) {
  S.ConstexprErroneous = true;
  S.FFDiag(Call, diag::note_constexpr_erroneous);
  return false;
}

/// Reports a diagnostic of <meta> or gtl of kind \p Kind at \p Loc.
static bool reportLibrary(InterpState &S, const CallExpr *Call,
                          SourceLocation Loc, uint64_t Kind, StringRef Msg) {
  DiagnosticsEngine &Diags = S.getASTContext().getDiagnostics();
  if (Kind == 0) {
    Diags.Report(Loc, diag::note_meta_library) << Msg;
    return true;
  }
  if (!Msg.empty())
    Diags.Report(Loc, diag::err_meta_library) << Msg;
  if (Kind == 3)
    return true;
  return endErroneous(S, Call);
}

/// Reports the message \p Msg (with \p Tag, if any) of kind \p Kind at
/// \p Loc.
static bool reportMessage(InterpState &S, const CallExpr *Call,
                          SourceLocation Loc, uint64_t Kind, StringRef Tag,
                          StringRef Msg) {
  DiagnosticsEngine &Diags = S.getASTContext().getDiagnostics();
  bool HasTag = !Tag.empty();
  switch (Kind) {
  case 0:
    // A print is a free-standing note, not one trailing an ignored diagnostic.
    Diags.setLastDiagnosticIgnored(false);
    if (HasTag)
      Diags.Report(Loc, diag::note_constexpr_message_tag) << Tag << Msg;
    else
      Diags.Report(Loc, diag::note_constexpr_message) << Msg;
    return true;
  case 1:
    if (HasTag)
      Diags.Report(Loc, diag::warn_constexpr_message_tag) << Tag << Msg;
    else
      Diags.Report(Loc, diag::warn_constexpr_message) << Msg;
    return true;
  default:
    if (HasTag)
      Diags.Report(Loc, diag::err_constexpr_message_tag) << Tag << Msg;
    else
      Diags.Report(Loc, diag::err_constexpr_message) << Msg;
    // The error makes the program ill-formed; kind 3 goes on.
    if (Kind == 3)
      return true;
    return endErroneous(S, Call);
  }
}

bool clang::interp::interp__builtin_constexpr_diag(InterpState &S, CodePtr OpPC,
                                                   const CallExpr *Call) {
  SmallString<32> Tag;
  SmallString<128> Msg;
  uint64_t Kind;
  bool Negative;
  if (!popDiagArgs(S, OpPC, Call, Kind, Negative, Tag, Msg))
    return false;
  // An error reported earlier ended the evaluation.
  if (S.ConstexprErroneous)
    return false;
  if (!checkKindAndTag(S, Call, Kind, Negative, Tag))
    return false;
  bool AtCaller = Kind & 16;
  bool Library = Kind & 32;
  Kind &= 15;

  // Only an evaluation that requires a constant expression reports; an error
  // fails an evaluation that does not report, so that the evaluation that
  // reports takes place.
  SourceLocation Loc;
  switch (getReportMode(S, OpPC, AtCaller, Loc)) {
  case ReportMode::Silent:
    return true;
  case ReportMode::NotReporting:
    return Kind < 2;
  case ReportMode::Report:
    break;
  }
  return Library ? reportLibrary(S, Call, Loc, Kind, Msg)
                 : reportMessage(S, Call, Loc, Kind, Tag, Msg);
}
