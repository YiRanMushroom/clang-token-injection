//===--- MetaNative.cpp - Native compile-time code -------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// __builtin_ti_native (BuiltinsTokenInjection.td): the evaluator side of
// native compile-time code (recon/spec/behavior.md 4.3). Sema does the work
// (TokenInjectionSema::nativeDecorate / nativeCall, SemaNative.cpp).
//
//===----------------------------------------------------------------------===//

#include "MetaEval.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Attr.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/QualTypeNames.h"
#include "clang/AST/TokenInjectionSema.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Basic/FileManager.h"
#include "clang/Basic/SourceManager.h"
#include "llvm/Support/Path.h"
#include <cstring>

using namespace clang;
using namespace clang::meta;

static bool readText(MetaContext &Ctx, unsigned PtrArg, ArrayRef<MetaArg> Args,
                     std::string &Text) {
  uint64_t N = Args[PtrArg + 1].getInt().getZExtValue();
  return N == 0 || Ctx.readString(PtrArg, N, Text);
}

/// The bytes [A, A + N) of raw memory (std::meta::raw, recon/spec/behavior.md
/// 17.6): a real address of the compiler.
static StringRef rawBytes(uint64_t A, uint64_t N) {
  return StringRef(reinterpret_cast<const char *>(uintptr_t(A)), N);
}

/// \p Path made absolute: a relative path is relative to the directory of
/// the source file of the call the program made (4.4).
static std::string pathAtCall(MetaContext &Ctx, StringRef Path) {
  SourceManager &SM = Ctx.getASTContext().getSourceManager();
  SmallString<256> P(Path);
  if (!llvm::sys::path::is_absolute(P)) {
    SourceLocation L = SM.getFileLoc(Ctx.getMetafunctionCallRange().getBegin());
    if (L.isValid())
      if (OptionalFileEntryRef F = SM.getFileEntryRefForID(SM.getFileID(L))) {
        SmallString<256> Dir(F->getDir().getName());
        llvm::sys::path::append(Dir, P);
        P = Dir;
      }
    SM.getFileManager().makeAbsolutePath(P);
  }
  llvm::sys::path::remove_dots(P, /*remove_dot_dot=*/true);
  return std::string(P.str());
}

/// error_in_file, error_at(info) and note_at(info): like error_at and
/// note_at on tokens, an error (\p Note false) or a note at \p At (the call
/// the program made if invalid) in an evaluation that reports. After an
/// error the program is ill-formed; the evaluation goes on.
static bool reportAt(MetaContext &Ctx, SourceLocation At, bool Note,
                     StringRef Msg, APValue &Result) {
  ASTContext &C = Ctx.getASTContext();
  Result = Ctx.makeStaticString("", C.CharTy);
  SourceLocation Loc;
  switch (Ctx.getRecoverableErrorMode(Loc)) {
  case MetaContext::RecoverableErrorMode::Report:
    break;
  case MetaContext::RecoverableErrorMode::Silent:
    return true;
  case MetaContext::RecoverableErrorMode::Fail:
    // An evaluation that does not report: an error ends it (the one that
    // reports follows), a note is dropped.
    if (Note)
      return true;
    Ctx.failHard(diag::note_ti_meta_diag_at) << Msg;
    return false;
  }
  if (At.isValid())
    Loc = At;
  DiagnosticsEngine &Diags = C.getDiagnostics();
  if (Note) {
    // A note of its own, not one trailing an ignored diagnostic.
    Diags.setLastDiagnosticIgnored(false);
    Diags.Report(Loc, diag::note_ti_meta_diag_at) << Msg;
  } else {
    Diags.Report(Loc, diag::err_ti_meta_diag_at) << Msg;
  }
  return true;
}

/// Where the entity \p R reflects is declared; invalid if nowhere.
static SourceLocation declarationLoc(const ReflectionValue &R) {
  const Decl *D = nullptr;
  if (R.isType())
    D = findTypeDecl(R.castAsType());
  else if (R.isDeclaration())
    D = R.castAsDeclaration();
  else if (R.isTemplate())
    D = R.castAsTemplate().getAsTemplateDecl();
  else if (R.isNamespace())
    D = R.castAsNamespace();
  else if (R.isParameter())
    D = R.castAsParameter();
  else if (R.isAnnotation())
    return R.castAsAnnotation()->getLocation();
  return D ? D->getLocation() : SourceLocation();
}

/// The text of a function template that forwards to the function template
/// \p FT under the name \p Last: the same template parameters (an unnamed
/// one gets a name) and parameter types, \p Spec before the return type,
/// and the body return ::f<P...>(static_cast<T&&>(p)...). Types are spelled
/// fully qualified.
/// The template head of \p TPL ("template <...>"; an unnamed parameter
/// gets a name, types fully qualified) into \p Head, and the arguments that
/// name its parameters ("T, N, Ts...") into \p Args.
static void templateHeadText(ASTContext &C, const TemplateParameterList *TPL,
                             std::string &Head, std::string &Args) {
  PrintingPolicy P(C.getLangOpts());
  P.SuppressUnwrittenScope = true;
  auto Ty = [&](QualType T) {
    return TypeName::getFullyQualifiedName(T, C, P,
                                           /*WithGlobalNsPrefix=*/true);
  };
  Head = "template <";
  llvm::raw_string_ostream HOS(Head);
  for (unsigned I = 0, N = TPL->size(); I != N; ++I) {
    const NamedDecl *ND = TPL->getParam(I);
    std::string Name = ND->getName().empty() ? "__tin_t" + std::to_string(I)
                                             : ND->getName().str();
    bool Pack = ND->isTemplateParameterPack();
    if (I) {
      HOS << ", ";
      Args += ", ";
    }
    if (const auto *T = dyn_cast<TemplateTypeParmDecl>(ND)) {
      HOS << (T->wasDeclaredWithTypename() ? "typename" : "class")
          << (Pack ? "... " : " ") << Name;
      if (T->hasDefaultArgument())
        HOS << " = "
            << Ty(T->getDefaultArgument().getArgument().getAsType());
    } else if (const auto *V = dyn_cast<NonTypeTemplateParmDecl>(ND)) {
      HOS << Ty(V->getType()) << (Pack ? "... " : " ") << Name;
      if (V->hasDefaultArgument()) {
        HOS << " = ";
        V->getDefaultArgument().getArgument().print(P, HOS,
                                                    /*IncludeType=*/false);
      }
    } else {
      const auto *TT = cast<TemplateTemplateParmDecl>(ND);
      TT->getTemplateParameters()->print(HOS, C, P);
      HOS << "class" << (Pack ? "... " : " ") << Name;
      if (TT->hasDefaultArgument()) {
        HOS << " = ";
        TT->getDefaultArgument().getArgument().print(P, HOS,
                                                     /*IncludeType=*/false);
      }
    }
    Args += Name + (Pack ? "..." : "");
  }
  HOS << ">";
}

static std::string forwarderText(ASTContext &C, const FunctionTemplateDecl *FT,
                                 StringRef Last, StringRef Spec) {
  PrintingPolicy P(C.getLangOpts());
  P.SuppressUnwrittenScope = true;
  auto Ty = [&](QualType T) {
    return TypeName::getFullyQualifiedName(T, C, P,
                                           /*WithGlobalNsPrefix=*/true);
  };
  std::string Head, Args, Params, Fwd;
  templateHeadText(C, FT->getTemplateParameters(), Head, Args);
  const FunctionDecl *FD = FT->getTemplatedDecl();
  unsigned I = 0;
  for (const ParmVarDecl *PD : FD->parameters()) {
    QualType T = PD->getType();
    bool Pack = false;
    if (const auto *PE = T->getAs<PackExpansionType>()) {
      T = PE->getPattern();
      Pack = true;
    }
    std::string Name = "__tin_p" + std::to_string(I);
    if (I++) {
      Params += ", ";
      Fwd += ", ";
    }
    Params += Ty(T) + (Pack ? "... " : " ") + Name;
    Fwd += "static_cast<" + Ty(T) + " &&>(" + Name + ")" + (Pack ? "..." : "");
  }
  std::string Q;
  llvm::raw_string_ostream QOS(Q);
  FD->printQualifiedName(QOS, P);
  return Head + " " + Spec.str() + " " + Ty(FD->getReturnType()) + " " +
         Last.str() + "(" + Params + ") { return ::" + Q + "<" + Args + ">(" +
         Fwd + "); }";
}

bool meta::evaluateNativeType(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                              APValue &Result) {
  // Op 0 (p, n): the type of the program known natively under p[0, n).
  TokenInjectionSema *TIS = Ctx.getEffectsHost();
  if (!TIS) {
    if (Ctx.getEvaluatorKind() == EvaluatorKind::Classic)
      return Ctx.failUnsupported();
    return false;
  }
  int64_t Op = Args[0].getInt().getSExtValue();
  // A macro found by lookup is reflected as members_of gives it (5.4a).
  auto AsMacro = [&] {
    if (!Result.isReflection() || !Result.getReflection().isDeclaration())
      return;
    if (const auto *FD =
            dyn_cast<FunctionDecl>(Result.getReflection().castAsDeclaration()))
      if (FD->hasAttr<TIMacroAttr>())
        Result = APValue(ReflectionValue::makeMacro(FD));
  };
  if (Op == 1 || Op == 2) {
    // Op 1 (h): the reflection the handle h of a native call stands for
    // (4.4); op 2 (): where the native::exception that left the last native
    // call points.
    uint64_t H = Op == 1 ? Args[1].getInt().getZExtValue() : ~uint64_t(0);
    if (!TIS->nativeReflection(H, Result)) {
      if (Op == 2) {
        Result = APValue(ReflectionValue());
        return true;
      }
      Ctx.failHard(diag::note_ti_bad_token_operation)
          << Ctx.getBuiltinName()
          << "a std::meta::native::info of a native call that has ended";
      return false;
    }
    return true;
  }
  if (Op == 3) {
    // Op 3 (r, p, n): std::meta::lookup(r, p[0, n)) (4.4); the null
    // reflection if nothing is found or the lookup fails (op 10 of
    // __builtin_ti_native gives the failure).
    std::string Name, Error;
    if (!readText(Ctx, 2, Args, Name))
      return false;
    if (!TIS->nativeLookup(Args[1].getValue(), Name, nullptr, Ctx.getLoc(),
                           Result, Error))
      Result = APValue(ReflectionValue());
    AsMacro();
    return true;
  }
  if (Op == 4) {
    // Op 4 (r, t): std::meta::lookup(r, t), t a token sequence; as op 3 (op
    // 14 of __builtin_ti_native gives the failure).
    const APValue &T = Args[2].getValue();
    std::string Error;
    if (!T.isReflection() || !T.getReflection().isTokenSequence() ||
        !TIS->nativeLookup(Args[1].getValue(), "",
                           T.getReflection().castAsTokenSequence(),
                           Ctx.getLoc(), Result, Error))
      Result = APValue(ReflectionValue());
    AsMacro();
    return true;
  }
  std::string Name;
  if (!readText(Ctx, 1, Args, Name))
    return false;
  QualType T = TIS->nativeTypeNamed(Name);
  Result = APValue(T.isNull() ? ReflectionValue() : ReflectionValue::makeType(T));
  return true;
}

bool meta::evaluateNative(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                          APValue &Result) {
  int64_t Op = Args[0].getInt().getSExtValue();
  if (Op == 3) {
    // Whether the declaration f is exported from its module: null if not.
    const APValue &F = Args[1].getValue();
    const Decl *D = nullptr;
    if (F.isReflection()) {
      const ReflectionValue &RV = F.getReflection();
      if (RV.isDeclaration())
        D = RV.castAsDeclaration();
      else if (RV.isTemplate())
        D = RV.castAsTemplate().getAsTemplateDecl();
      else if (RV.isType())
        D = RV.castAsType()->getAsTagDecl();
    }
    if (D && D->isInExportDeclContext()) {
      Result = Ctx.makeStaticString("", Ctx.getASTContext().CharTy);
    } else {
      Result = APValue(APValue::LValueBase(), CharUnits::Zero(),
                       APValue::NoLValuePath(), /*IsNullPtr=*/true);
    }
    return true;
  }
  if (Op == 5) {
    // (f, p, n, impl): the declaration of a function template that forwards
    // to the function template f under the name p[0, n), inline (impl) or
    // consteval.
    const APValue &F = Args[1].getValue();
    const FunctionTemplateDecl *FT = nullptr;
    if (F.isReflection()) {
      const ReflectionValue &RV = F.getReflection();
      if (RV.isTemplate())
        FT = dyn_cast_or_null<FunctionTemplateDecl>(
            RV.castAsTemplate().getAsTemplateDecl());
      else if (RV.isDeclaration())
        FT = dyn_cast<FunctionTemplateDecl>(RV.castAsDeclaration());
    }
    std::string Name;
    if (!FT || !readText(Ctx, 2, Args, Name)) {
      Ctx.failHard(diag::note_ti_bad_token_operation)
          << Ctx.getBuiltinName() << "5: not a function template";
      return false;
    }
    bool Impl = Args[4].getInt().getBoolValue();
    Result = Ctx.makeStaticString(
        forwarderText(Ctx.getASTContext(), FT, Name,
                      Impl ? "inline" : "consteval"),
        Ctx.getASTContext().CharTy);
    return true;
  }
  if (Op == 6) {
    // (c, p, n): the declaration of an alias template p[0, n) with the
    // template parameters of the class template c, naming c (@wire(name) on
    // a class template, recon/spec/behavior.md 4.2).
    const APValue &F = Args[1].getValue();
    const ClassTemplateDecl *CT = nullptr;
    if (F.isReflection()) {
      const ReflectionValue &RV = F.getReflection();
      if (RV.isTemplate())
        CT = dyn_cast_or_null<ClassTemplateDecl>(
            RV.castAsTemplate().getAsTemplateDecl());
      else if (RV.isDeclaration())
        CT = dyn_cast<ClassTemplateDecl>(RV.castAsDeclaration());
    }
    std::string Name;
    if (!CT || !readText(Ctx, 2, Args, Name)) {
      Ctx.failHard(diag::note_ti_bad_token_operation)
          << Ctx.getBuiltinName() << "6: not a class template";
      return false;
    }
    ASTContext &C = Ctx.getASTContext();
    std::string Head, TArgs, Q;
    templateHeadText(C, CT->getTemplateParameters(), Head, TArgs);
    llvm::raw_string_ostream QOS(Q);
    PrintingPolicy P(C.getLangOpts());
    P.SuppressUnwrittenScope = true;
    CT->printQualifiedName(QOS, P);
    Result = Ctx.makeStaticString(Head + " using " + Name + " = ::" + Q + "<" +
                                      TArgs + ">;",
                                  C.CharTy);
    return true;
  }
  if (Op == 9) {
    // std::meta::native (4.4). 9 (r): a handle for the reflection r in the
    // next native call (its arguments); 8 bytes.
    TokenInjectionSema *TIS = Ctx.getEffectsHost();
    if (!TIS) {
      if (Ctx.getEvaluatorKind() == EvaluatorKind::Classic)
        return Ctx.failUnsupported();
      return false;
    }
    const APValue &R = Args[1].getValue();
    if (!R.isReflection()) {
      Ctx.failHard(diag::note_ti_bad_token_operation)
          << Ctx.getBuiltinName() << "not a reflection";
      return false;
    }
    uint64_t H = TIS->nativeHandle(R, /*ForNextCall=*/true);
    std::string B;
    for (int I = 0; I < 8; ++I)
      B.push_back(static_cast<char>((H >> (8 * I)) & 0xff));
    Result = Ctx.makeStaticString(B, Ctx.getASTContext().CharTy);
    return true;
  }
  if (Op >= 10 && Op <= 14) {
    // 4.4, in std::meta and std::meta::native. 10 (r, p, n): why
    // lookup(r, p[0, n)) fails, null if it does not; 14 (r, t): the same
    // for the token sequence t. 11 (p, n):
    // depends_on(p[0, n)). 12 (p, n, line, column, mp, mn):
    // error_in_file(p[0, n), line, column, mp[0, mn]). 13 (r, k, mp, mn):
    // error_at(r, mp[0, mn]) (k 0) or note_at(r, mp[0, mn]) (k 2).
    ASTContext &C = Ctx.getASTContext();
    TokenInjectionSema *TIS = Ctx.getEffectsHost();
    if (!TIS) {
      if (Ctx.getEvaluatorKind() == EvaluatorKind::Classic)
        return Ctx.failUnsupported();
      return false;
    }
    if (Op == 10 || Op == 14) {
      std::string Name, Error;
      APValue R;
      const TokenSequence *Tokens = nullptr;
      if (Op == 14) {
        const APValue &T = Args[2].getValue();
        if (!T.isReflection() || !T.getReflection().isTokenSequence()) {
          Ctx.failHard(diag::note_ti_bad_token_operation)
              << Ctx.getBuiltinName() << "a token sequence is expected";
          return false;
        }
        Tokens = T.getReflection().castAsTokenSequence();
      } else if (!readText(Ctx, 2, Args, Name)) {
        return false;
      }
      if (TIS->nativeLookup(Args[1].getValue(), Name, Tokens, Ctx.getLoc(), R,
                            Error)) {
        Result = APValue(APValue::LValueBase(), CharUnits::Zero(),
                         APValue::NoLValuePath(), /*IsNullPtr=*/true);
        return true;
      }
      Result = Ctx.makeStaticString(Error, C.CharTy);
      return true;
    }
    if (Op == 11) {
      std::string Path;
      if (!readText(Ctx, 1, Args, Path))
        return false;
      // The path recorded, made absolute: what native code opens (4.4).
      Path = pathAtCall(Ctx, Path);
      TIS->nativeDependsOn(Path);
      Result = Ctx.makeStaticString(Path, C.CharTy);
      return true;
    }
    if (Op == 12) {
      std::string Path, Msg;
      if (!readText(Ctx, 1, Args, Path) || !readText(Ctx, 5, Args, Msg))
        return false;
      int64_t Line = Args[3].getInt().getSExtValue();
      int64_t Col = Args[4].getInt().getSExtValue();
      Path = pathAtCall(Ctx, Path);
      SourceManager &SM = C.getSourceManager();
      SourceLocation At;
      if (Line > 0)
        if (OptionalFileEntryRef F =
                SM.getFileManager().getOptionalFileRef(Path)) {
          FileID FID = SM.getOrCreateFileID(*F, SrcMgr::C_User);
          At = SM.translateLineCol(FID, unsigned(Line),
                                   unsigned(Col > 0 ? Col : 1));
        }
      if (At.isInvalid())
        // A file the compiler cannot open: the place in the message.
        Msg = Path + ":" + std::to_string(Line) + ":" + std::to_string(Col) +
              ": " + Msg;
      return reportAt(Ctx, At, /*Note=*/false, Msg, Result);
    }
    std::string Msg;
    if (!readText(Ctx, 3, Args, Msg))
      return false;
    const APValue &R = Args[1].getValue();
    SourceLocation At =
        R.isReflection() ? declarationLoc(R.getReflection()) : SourceLocation();
    bool Note = Args[2].getInt().getZExtValue() == 2;
    return reportAt(Ctx, At, Note, Msg, Result);
  }
  if (Op == 15) {
    // (p): std::meta::native::request_execution_policy(p) (4.1), p 0
    // (in_process) or 1 (isolated): an effect, on the module interface being
    // compiled.
    TokenInjectionSema *TIS = Ctx.getEffectsHost();
    if (!TIS || (Ctx.getSemaProxy() && Ctx.getSemaProxy()->isTried())) {
      if (Ctx.getEvaluatorKind() == EvaluatorKind::Classic)
        return Ctx.failUnsupported();
      return false;
    }
    int64_t P = Args[1].getInt().getSExtValue();
    if (P != 0 && P != 1) {
      Ctx.failHard(diag::note_ti_bad_token_operation)
          << Ctx.getBuiltinName() << "15: not an execution_policy";
      return false;
    }
    TIS->nativeRequestPolicy(unsigned(P),
                             Ctx.getMetafunctionCallRange().getBegin());
    Result = APValue(APValue::LValueBase(), CharUnits::Zero(),
                     APValue::NoLValuePath(), /*IsNullPtr=*/true);
    return true;
  }
  if (Op < 0 || Op > 4)
  {
    Ctx.failHard(diag::note_ti_bad_token_operation)
        << Ctx.getBuiltinName() << std::to_string(Op);
    return false;
  }
  // A native call and the record of a decoration are effects: only in an
  // evaluation the language requires, not in one the compiler only tries
  // (4.3), where the call is quietly not a constant expression.
  TokenInjectionSema *TIS = Ctx.getEffectsHost();
  if (!TIS || (Ctx.getSemaProxy() && Ctx.getSemaProxy()->isTried())) {
    if (Ctx.getEvaluatorKind() == EvaluatorKind::Classic)
      return Ctx.failUnsupported();
    return false;
  }
  if (Op == 2) {
    // (a, n, r), raw memory (std::meta::raw, 17.6): [a, a + n) is the 8-byte
    // length of the values of the template arguments, those values and the
    // encoded list of the arguments (std::meta::__native_call_impl), given to
    // the native side in place. The result goes to new raw memory of the
    // evaluation; the 24 bytes at r get its kind ('v', 'x' or 'n'), its
    // address and its length.
    StringRef In = rawBytes(Args[1].getInt().getZExtValue(),
                            Args[2].getInt().getZExtValue());
    std::string Out;
    const FunctionDecl *FD = Ctx.getCallingFunction();
    SourceRange Call = Ctx.getCallingFunctionCallRange();
    if (Call.isInvalid())
      Call = Ctx.getMetafunctionCallRange();
    SemaProxy *SP = Ctx.getSemaProxy();
    DiagnosticsEngine &Diags = Ctx.getASTContext().getDiagnostics();
    unsigned Errors = Diags.getNumErrors();
    if (!FD || !TIS->nativeCall(FD, In, Out, Call.getBegin(),
                                SP ? SP->getInjectionSource()
                                   : InjectionSource(),
                                Ctx.getCallerOfCallingFunction())) {
      // The call reported its error (spec 20: the only one); a call not
      // run (-fnative-calls=none) is not a constant expression.
      if (Diags.getNumErrors() != Errors)
        return Ctx.failReported();
      Ctx.failHard(diag::note_ti_native_call_failed)
          << (FD ? FD->getQualifiedNameAsString() : std::string("?"));
      return false;
    }
    StringRef Body = StringRef(Out).drop_front();
    uint64_t B = 0;
    if (!Ctx.allocateRaw(Body.size(), B))
      return false;
    std::memcpy(reinterpret_cast<void *>(uintptr_t(B)), Body.data(),
                Body.size());
    uint64_t Slot[3] = {uint64_t((unsigned char)Out[0]), B, Body.size()};
    std::memcpy(reinterpret_cast<void *>(
                    uintptr_t(Args[3].getInt().getZExtValue())),
                Slot, sizeof(Slot));
    Result = APValue(APValue::LValueBase(), CharUnits::Zero(),
                     APValue::NoLValuePath(), /*IsNullPtr=*/true);
    return true;
  }
  // Op 0, 1: the decorators; op 4: the name of a class.
  Decl *D = nullptr;
  const APValue &F = Args[1].getValue();
  if (F.isReflection()) {
    const ReflectionValue &RV = F.getReflection();
    if (Op == 4) {
      if (RV.isType())
        D = RV.castAsType()->getAsTagDecl();
    } else if (RV.isDeclaration()) {
      D = const_cast<ValueDecl *>(RV.castAsDeclaration());
    } else if (RV.isTemplate()) {
      D = RV.castAsTemplate().getAsTemplateDecl();
    }
  }
  std::string Name;
  if (!readText(Ctx, 2, Args, Name))
    return false;
  // A leading '::' names the global namespace: the same name without it.
  if (StringRef(Name).starts_with("::"))
    Name.erase(0, 2);
  // A function's own qualified name is the same as no name (4.3): nothing
  // more is declared.
  if (Op != 4 && D && D->getAsFunction()) {
    StringRef Given = Name;
    PrintingPolicy P(Ctx.getASTContext().getLangOpts());
    P.SuppressInlineNamespace =
        llvm::to_underlying(PrintingPolicy::SuppressInlineNamespaceMode::All);
    P.SuppressUnwrittenScope = true;
    std::string Own;
    llvm::raw_string_ostream OS(Own);
    D->getAsFunction()->printQualifiedName(OS, P);
    if (Given == Own)
      Name.clear();
  }
  if (!TIS->nativeDecorate(/*Implementation=*/Op == 1, D, Name,
                           Ctx.getMetafunctionCallRange()))
    return Ctx.failReported(); // it reported the error
  Result = Ctx.makeStaticString(Name, Ctx.getASTContext().CharTy);
  return true;
}
