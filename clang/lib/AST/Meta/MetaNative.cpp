//===--- MetaNative.cpp - Native compile-time code
//-------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// __builtin_ti_native (BuiltinsTokenInjection.td): the evaluator side of
// native compile-time code. Sema does the work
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

/// The bytes [A, A + N) of raw memory (std::meta::raw): a real address of
/// the compiler.
static StringRef rawBytes(uint64_t A, uint64_t N) {
  return StringRef(reinterpret_cast<const char *>(uintptr_t(A)), N);
}

/// \p Path made absolute: a relative path is relative to the directory of
/// the source file of the call the program made.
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

/// \p T spelled fully qualified, from the global namespace.
static std::string qualifiedType(ASTContext &C, const PrintingPolicy &P,
                                 QualType T) {
  return TypeName::getFullyQualifiedName(T, C, P, /*WithGlobalNsPrefix=*/true);
}

/// The printing policy of the declarations made as text: no unwritten
/// scopes.
static PrintingPolicy textPolicy(ASTContext &C) {
  PrintingPolicy P(C.getLangOpts());
  P.SuppressUnwrittenScope = true;
  return P;
}

/// The template head of \p TPL ("template <...>"; an unnamed parameter gets
/// a name, types fully qualified) into \p Head, and the arguments that name
/// its parameters ("T, N, Ts...") into \p Args.
static void templateHeadText(ASTContext &C, const TemplateParameterList *TPL,
                             std::string &Head, std::string &Args) {
  PrintingPolicy P = textPolicy(C);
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
            << qualifiedType(C, P,
                             T->getDefaultArgument().getArgument().getAsType());
    } else if (const auto *V = dyn_cast<NonTypeTemplateParmDecl>(ND)) {
      HOS << qualifiedType(C, P, V->getType()) << (Pack ? "... " : " ") << Name;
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

/// The text of a function template that forwards to the function template
/// \p FT under the name \p Last: the same template parameters (an unnamed
/// one gets a name) and parameter types, \p Spec before the return type,
/// and the body return ::f<P...>(static_cast<T&&>(p)...). Types are spelled
/// fully qualified.
static std::string forwarderText(ASTContext &C, const FunctionTemplateDecl *FT,
                                 StringRef Last, StringRef Spec) {
  PrintingPolicy P = textPolicy(C);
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
    std::string Type = qualifiedType(C, P, T);
    Params += Type + (Pack ? "... " : " ") + Name;
    Fwd += "static_cast<" + Type + " &&>(" + Name + ")" + (Pack ? "..." : "");
  }
  std::string Q;
  llvm::raw_string_ostream QOS(Q);
  FD->printQualifiedName(QOS, P);
  return Head + " " + Spec.str() + " " +
         qualifiedType(C, P, FD->getReturnType()) + " " + Last.str() + "(" +
         Params + ") { return ::" + Q + "<" + Args + ">(" + Fwd + "); }";
}

/// The null pointer to char: no text.
static APValue nullText() {
  return APValue(APValue::LValueBase(), CharUnits::Zero(),
                 APValue::NoLValuePath(), /*IsNullPtr=*/true);
}

/// The host of the evaluation's effects; null where the evaluation may have
/// none (speculation, potential constant expression checks, folding), after
/// a note only in the classic evaluator, which cannot have them. With
/// \p LanguageRequired, also null in an evaluation the compiler only tries,
/// where a native call is quietly not a constant expression.
static TokenInjectionSema *getEffectsHost(MetaContext &Ctx,
                                          bool LanguageRequired = false) {
  TokenInjectionSema *TIS = Ctx.getEffectsHost();
  if (TIS && LanguageRequired && Ctx.getSemaProxy() &&
      Ctx.getSemaProxy()->isTried())
    TIS = nullptr;
  if (!TIS && Ctx.getEvaluatorKind() == EvaluatorKind::Classic)
    Ctx.failUnsupported();
  return TIS;
}

/// Fails the evaluation with a note that \p What is wrong with an operation
/// of the builtin.
static bool failOperation(MetaContext &Ctx, StringRef What) {
  Ctx.failHard(diag::note_ti_bad_token_operation)
      << Ctx.getBuiltinName() << What;
  return false;
}

/// The template (or the declaration of one) \p F reflects, if it is a
/// \p TemplateKind.
template <class TemplateKind>
static const TemplateKind *templateOf(const APValue &F) {
  if (!F.isReflection())
    return nullptr;
  const ReflectionValue &RV = F.getReflection();
  if (RV.isTemplate())
    return dyn_cast_or_null<TemplateKind>(
        RV.castAsTemplate().getAsTemplateDecl());
  if (RV.isDeclaration())
    return dyn_cast<TemplateKind>(RV.castAsDeclaration());
  return nullptr;
}

/// A macro found by lookup is reflected as members_of gives it.
static void asMacro(APValue &Result) {
  if (!Result.isReflection() || !Result.getReflection().isDeclaration())
    return;
  if (const auto *FD =
          dyn_cast<FunctionDecl>(Result.getReflection().castAsDeclaration()))
    if (FD->hasAttr<TIMacroAttr>())
      Result = APValue(ReflectionValue::makeMacro(FD));
}

bool meta::evaluateNativeType(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                              APValue &Result) {
  TokenInjectionSema *TIS = getEffectsHost(Ctx);
  if (!TIS)
    return false;
  int64_t Op = Args[0].getInt().getSExtValue();
  if (Op == 1 || Op == 2) {
    // 1 (h): the reflection the handle h of a native call stands for; 2 ():
    // where the native::exception that left the last native call points.
    uint64_t H = Op == 1 ? Args[1].getInt().getZExtValue() : ~uint64_t(0);
    if (TIS->nativeReflection(H, Result))
      return true;
    if (Op == 1)
      return failOperation(
          Ctx, "a std::meta::native::info of a native call that has ended");
    Result = APValue(ReflectionValue());
    return true;
  }
  if (Op == 3 || Op == 4) {
    // 3 (r, p, n): std::meta::lookup(r, p[0, n)); 4 (r, t): the same for the
    // token sequence t. The null reflection if nothing is found or the
    // lookup fails (__builtin_ti_native 10 and 14 give the failure).
    std::string Name, Error;
    const TokenSequence *Tokens = nullptr;
    if (Op == 3 && !readText(Ctx, 2, Args, Name))
      return false;
    if (Op == 4) {
      const APValue &T = Args[2].getValue();
      if (T.isReflection() && T.getReflection().isTokenSequence())
        Tokens = T.getReflection().castAsTokenSequence();
    }
    if ((Op == 4 && !Tokens) ||
        !TIS->nativeLookup(Args[1].getValue(), Name, Tokens, Ctx.getLoc(),
                           Result, Error))
      Result = APValue(ReflectionValue());
    asMacro(Result);
    return true;
  }
  // 0 (p, n): the type of the program known natively under p[0, n).
  std::string Name;
  if (!readText(Ctx, 1, Args, Name))
    return false;
  QualType T = TIS->nativeTypeNamed(Name);
  Result =
      APValue(T.isNull() ? ReflectionValue() : ReflectionValue::makeType(T));
  return true;
}

/// 3 (f): whether the declaration f is exported from its module: null if
/// not.
static bool evaluateExported(MetaContext &Ctx, const APValue &F,
                             APValue &Result) {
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
  Result = D && D->isInExportDeclContext()
               ? Ctx.makeStaticString("", Ctx.getASTContext().CharTy)
               : nullText();
  return true;
}

/// 5 (f, p, n, impl): the declaration of a function template that forwards
/// to the function template f under the name p[0, n), inline (impl) or
/// consteval.
static bool evaluateForwarder(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                              APValue &Result) {
  const auto *FT = templateOf<FunctionTemplateDecl>(Args[1].getValue());
  std::string Name;
  if (!FT || !readText(Ctx, 2, Args, Name))
    return failOperation(Ctx, "5: not a function template");
  bool Impl = Args[4].getInt().getBoolValue();
  Result = Ctx.makeStaticString(forwarderText(Ctx.getASTContext(), FT, Name,
                                              Impl ? "inline" : "consteval"),
                                Ctx.getASTContext().CharTy);
  return true;
}

/// 6 (c, p, n): the declaration of an alias template p[0, n) with the
/// template parameters of the class template c, naming c (@wire(name) on a
/// class template).
static bool evaluateAliasTemplate(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                                  APValue &Result) {
  const auto *CT = templateOf<ClassTemplateDecl>(Args[1].getValue());
  std::string Name;
  if (!CT || !readText(Ctx, 2, Args, Name))
    return failOperation(Ctx, "6: not a class template");
  ASTContext &C = Ctx.getASTContext();
  std::string Head, TArgs, Q;
  templateHeadText(C, CT->getTemplateParameters(), Head, TArgs);
  llvm::raw_string_ostream QOS(Q);
  CT->printQualifiedName(QOS, textPolicy(C));
  Result = Ctx.makeStaticString(
      Head + " using " + Name + " = ::" + Q + "<" + TArgs + ">;", C.CharTy);
  return true;
}

/// 9 (r): a handle for the reflection r in the next native call (its
/// arguments); 8 bytes.
static bool evaluateHandle(MetaContext &Ctx, TokenInjectionSema &TIS,
                           const APValue &R, APValue &Result) {
  if (!R.isReflection())
    return failOperation(Ctx, "not a reflection");
  uint64_t H = TIS.nativeHandle(R, /*ForNextCall=*/true);
  std::string B;
  for (int I = 0; I < 8; ++I)
    B.push_back(static_cast<char>((H >> (8 * I)) & 0xff));
  Result = Ctx.makeStaticString(B, Ctx.getASTContext().CharTy);
  return true;
}

/// 10 (r, p, n): why lookup(r, p[0, n)) fails, null if it does not; 14 (r,
/// t): the same for the token sequence t.
static bool evaluateLookupFailure(MetaContext &Ctx, TokenInjectionSema &TIS,
                                  int64_t Op, ArrayRef<MetaArg> Args,
                                  APValue &Result) {
  std::string Name, Error;
  const TokenSequence *Tokens = nullptr;
  if (Op == 14) {
    const APValue &T = Args[2].getValue();
    if (!T.isReflection() || !T.getReflection().isTokenSequence())
      return failOperation(Ctx, "a token sequence is expected");
    Tokens = T.getReflection().castAsTokenSequence();
  } else if (!readText(Ctx, 2, Args, Name)) {
    return false;
  }
  APValue R;
  if (TIS.nativeLookup(Args[1].getValue(), Name, Tokens, Ctx.getLoc(), R,
                       Error))
    Result = nullText();
  else
    Result = Ctx.makeStaticString(Error, Ctx.getASTContext().CharTy);
  return true;
}

/// 11 (p, n): depends_on(p[0, n)); the path recorded, made absolute: what
/// native code opens.
static bool evaluateDependsOn(MetaContext &Ctx, TokenInjectionSema &TIS,
                              ArrayRef<MetaArg> Args, APValue &Result) {
  std::string Path;
  if (!readText(Ctx, 1, Args, Path))
    return false;
  Path = pathAtCall(Ctx, Path);
  TIS.nativeDependsOn(Path);
  Result = Ctx.makeStaticString(Path, Ctx.getASTContext().CharTy);
  return true;
}

/// 12 (p, n, line, column, mp, mn): error_in_file(p[0, n), line, column,
/// mp[0, mn]).
static bool evaluateErrorInFile(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                                APValue &Result) {
  std::string Path, Msg;
  if (!readText(Ctx, 1, Args, Path) || !readText(Ctx, 5, Args, Msg))
    return false;
  int64_t Line = Args[3].getInt().getSExtValue();
  int64_t Col = Args[4].getInt().getSExtValue();
  Path = pathAtCall(Ctx, Path);
  SourceManager &SM = Ctx.getASTContext().getSourceManager();
  SourceLocation At;
  if (Line > 0)
    if (OptionalFileEntryRef F = SM.getFileManager().getOptionalFileRef(Path)) {
      FileID FID = SM.getOrCreateFileID(*F, SrcMgr::C_User);
      At =
          SM.translateLineCol(FID, unsigned(Line), unsigned(Col > 0 ? Col : 1));
    }
  if (At.isInvalid())
    // A file the compiler cannot open: the place in the message.
    Msg = Path + ":" + std::to_string(Line) + ":" + std::to_string(Col) + ": " +
          Msg;
  return reportAt(Ctx, At, /*Note=*/false, Msg, Result);
}

/// 13 (r, k, mp, mn): error_at(r, mp[0, mn]) (k 0) or note_at(r, mp[0, mn])
/// (k 2).
static bool evaluateDiagAt(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                           APValue &Result) {
  std::string Msg;
  if (!readText(Ctx, 3, Args, Msg))
    return false;
  const APValue &R = Args[1].getValue();
  SourceLocation At =
      R.isReflection() ? declarationLoc(R.getReflection()) : SourceLocation();
  bool Note = Args[2].getInt().getZExtValue() == 2;
  return reportAt(Ctx, At, Note, Msg, Result);
}

/// 15 (p): std::meta::native::request_execution_policy(p), p 0 (in_process)
/// or 1 (isolated): an effect, on the module interface being compiled.
static bool evaluateRequestPolicy(MetaContext &Ctx, TokenInjectionSema &TIS,
                                  const MetaArg &Arg, APValue &Result) {
  int64_t P = Arg.getInt().getSExtValue();
  if (P != 0 && P != 1)
    return failOperation(Ctx, "15: not an execution_policy");
  TIS.nativeRequestPolicy(unsigned(P),
                          Ctx.getMetafunctionCallRange().getBegin());
  Result = nullText();
  return true;
}

/// 2 (a, n, r), raw memory (std::meta::raw): [a, a + n) is the 8-byte length
/// of the values of the template arguments, those values and the encoded
/// list of the arguments (std::meta::__native_call_impl), given to the
/// native side in place. The result goes to new raw memory of the
/// evaluation; the 24 bytes at r get its kind ('v', 'x' or 'n'), its address
/// and its length.
static bool evaluateCall(MetaContext &Ctx, TokenInjectionSema &TIS,
                         ArrayRef<MetaArg> Args, APValue &Result) {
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
  if (!FD || !TIS.nativeCall(FD, In, Out, Call.getBegin(),
                             SP ? SP->getInjectionSource() : InjectionSource(),
                             Ctx.getCallerOfCallingFunction())) {
    // The call reported its error (the only one); a call not run
    // (-fnative-calls=none) is not a constant expression.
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
  std::memcpy(reinterpret_cast<void *>(uintptr_t(B)), Body.data(), Body.size());
  uint64_t Slot[3] = {uint64_t((unsigned char)Out[0]), B, Body.size()};
  std::memcpy(
      reinterpret_cast<void *>(uintptr_t(Args[3].getInt().getZExtValue())),
      Slot, sizeof(Slot));
  Result = nullText();
  return true;
}

/// 0 (f, p, n) and 1 (f, p, n): the decorators native_consteval_as and
/// native_consteval_implementation_as; 4 (t, p, n): the name of a class.
static bool evaluateDecorate(MetaContext &Ctx, TokenInjectionSema &TIS,
                             int64_t Op, ArrayRef<MetaArg> Args,
                             APValue &Result) {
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
  // A function's own qualified name is the same as no name: nothing more is
  // declared.
  if (Op != 4 && D && D->getAsFunction()) {
    PrintingPolicy P(Ctx.getASTContext().getLangOpts());
    P.SuppressInlineNamespace =
        llvm::to_underlying(PrintingPolicy::SuppressInlineNamespaceMode::All);
    P.SuppressUnwrittenScope = true;
    std::string Own;
    llvm::raw_string_ostream OS(Own);
    D->getAsFunction()->printQualifiedName(OS, P);
    if (Name == Own)
      Name.clear();
  }
  if (!TIS.nativeDecorate(/*Implementation=*/Op == 1, D, Name,
                          Ctx.getMetafunctionCallRange()))
    return Ctx.failReported(); // it reported the error
  Result = Ctx.makeStaticString(Name, Ctx.getASTContext().CharTy);
  return true;
}

bool meta::evaluateNative(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                          APValue &Result) {
  int64_t Op = Args[0].getInt().getSExtValue();
  // The operations that make text: no effect.
  switch (Op) {
  case 3:
    return evaluateExported(Ctx, Args[1].getValue(), Result);
  case 5:
    return evaluateForwarder(Ctx, Args, Result);
  case 6:
    return evaluateAliasTemplate(Ctx, Args, Result);
  default:
    break;
  }
  if (Op < 0 || Op == 7 || Op == 8 || Op > 15)
    return failOperation(Ctx, std::to_string(Op));
  // A native call, the record of a decoration and a policy request are
  // effects only in an evaluation the language requires.
  bool LanguageRequired = Op <= 4 || Op == 15;
  TokenInjectionSema *TIS = getEffectsHost(Ctx, LanguageRequired);
  if (!TIS)
    return false;
  switch (Op) {
  case 2:
    return evaluateCall(Ctx, *TIS, Args, Result);
  case 9:
    return evaluateHandle(Ctx, *TIS, Args[1].getValue(), Result);
  case 10:
  case 14:
    return evaluateLookupFailure(Ctx, *TIS, Op, Args, Result);
  case 11:
    return evaluateDependsOn(Ctx, *TIS, Args, Result);
  case 12:
    return evaluateErrorInFile(Ctx, Args, Result);
  case 13:
    return evaluateDiagAt(Ctx, Args, Result);
  case 15:
    return evaluateRequestPolicy(Ctx, *TIS, Args[1], Result);
  default:
    return evaluateDecorate(Ctx, *TIS, Op, Args, Result);
  }
}
