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
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/QualTypeNames.h"
#include "clang/AST/TokenInjectionSema.h"
#include "clang/Basic/DiagnosticTokenInjection.h"

using namespace clang;
using namespace clang::meta;

static bool readText(MetaContext &Ctx, unsigned PtrArg, ArrayRef<MetaArg> Args,
                     std::string &Text) {
  uint64_t N = Args[PtrArg + 1].getInt().getZExtValue();
  return N == 0 || Ctx.readString(PtrArg, N, Text);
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
  if (Op < 0 || Op > 4)
  {
    Ctx.failHard(diag::note_ti_bad_token_operation)
        << Ctx.getBuiltinName() << std::to_string(Op);
    return false;
  }
  // A native call and the record of a decoration are effects: only in an
  // evaluation the language requires.
  TokenInjectionSema *TIS = Ctx.getEffectsHost();
  if (!TIS) {
    if (Ctx.getEvaluatorKind() == EvaluatorKind::Classic)
      return Ctx.failUnsupported();
    return false;
  }
  if (Op == 2) {
    std::string In, Out;
    if (!readText(Ctx, 1, Args, In))
      return false;
    const FunctionDecl *FD = Ctx.getCallingFunction();
    SourceRange Call = Ctx.getCallingFunctionCallRange();
    if (Call.isInvalid())
      Call = Ctx.getMetafunctionCallRange();
    if (!FD || !TIS->nativeCall(FD, In, Out, Call.getBegin())) {
      Ctx.failHard(diag::note_ti_native_call_failed)
          << (FD ? FD->getQualifiedNameAsString() : std::string("?"));
      return false;
    }
    std::string R;
    uint64_t Len = Out.size();
    for (int I = 0; I < 8; ++I)
      R.push_back(static_cast<char>((Len >> (8 * I)) & 0xff));
    R += Out;
    Result = Ctx.makeStaticString(R, Ctx.getASTContext().CharTy);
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
                           Ctx.getMetafunctionCallRange())) {
    Ctx.failHard(diag::note_ti_native_decorate_failed)
        << (Op == 4   ? "wire_as"
            : Op == 1 ? "native_consteval_implementation_as"
                      : "native_consteval_as");
    return false;
  }
  Result = Ctx.makeStaticString(Name, Ctx.getASTContext().CharTy);
  return true;
}
