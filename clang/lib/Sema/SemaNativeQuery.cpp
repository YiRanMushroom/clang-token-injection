//===--- SemaNativeQuery.cpp - Native code asking the compiler ------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  std::meta::native (recon/spec/behavior.md 4.4): during a native call,
//  native code asks the compiler (lib/Headers/cxx/__meta/native_query.h).
//
//  A query names a std::meta function; the compiler calls it, at the place of
//  the native call, with the arguments rebuilt from their encoding, and
//  encodes the result by its type with std::meta::__native_answer (header
//  code). Nothing here knows the functions one by one: the native side's
//  functions come from one table (native_queries.def), and this side is
//  generic.
//
//  Reflections cross as handles of the native call that obtained them
//  (QueryFrame): the generation of the call in the high 32 bits, an index in
//  its table in the low ones; 0 is the null reflection. A handle of a call
//  that has ended (other than the one that ended last, whose result is being
//  read) is stale.
//
//===----------------------------------------------------------------------===//

#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/Expr.h"
#include "clang/AST/ExprCXX.h"
#include "clang/Basic/CharInfo.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Lex/PPCallbacks.h"
#include "clang/Lex/Preprocessor.h"
#include "clang/Sema/EnterExpressionEvaluationContext.h"
#include "clang/Sema/Initialization.h"
#include "clang/Sema/Lookup.h"
#include "clang/Sema/MandatedEvaluation.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaNative.h"
#include "clang/Sema/SemaTokenInjection.h"
#include "clang/Sema/SemaProxy.h"
#include "llvm/ADT/FoldingSet.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/Support/Process.h"
#include <cstdlib>
#include <cstring>
#include <mutex>

using namespace clang;

namespace {
/// A decoded std::meta::wire_data value (wire.h __serialize).
struct Wire {
  char Kind = 0; // 'i', 'u', 'f', 's', 'l'
  long long I = 0;
  unsigned long long U = 0;
  std::string S;
  std::vector<Wire> L;

  unsigned long long asU() const { return Kind == 'i' ? (unsigned long long)I : U; }
  long long asI() const { return Kind == 'u' ? (long long)U : I; }
};

bool get8(const char *&P, const char *E, unsigned long long &V) {
  if (E - P < 8)
    return false;
  V = 0;
  for (int I = 0; I < 8; ++I)
    V |= (unsigned long long)(unsigned char)P[I] << (8 * I);
  P += 8;
  return true;
}

bool parseWire(const char *&P, const char *E, Wire &W, unsigned Depth = 0) {
  if (P == E || Depth > 64)
    return false;
  W.Kind = *P++;
  unsigned long long N = 0;
  switch (W.Kind) {
  case 'i':
    if (!get8(P, E, N))
      return false;
    W.I = (long long)N;
    return true;
  case 'u':
    return get8(P, E, W.U);
  case 's':
    if (!get8(P, E, N) || (unsigned long long)(E - P) < N)
      return false;
    W.S.assign(P, N);
    P += N;
    return true;
  case 'l':
    if (!get8(P, E, N) || N > (unsigned long long)(E - P))
      return false;
    W.L.resize(N);
    for (Wire &X : W.L)
      if (!parseWire(P, E, X, Depth + 1))
        return false;
    return true;
  default:
    // Floating-point values are not sent in queries.
    return false;
  }
}

void put8(std::string &S, unsigned long long V) {
  for (int I = 0; I < 8; ++I)
    S += char((V >> (8 * I)) & 0xff);
}

/// The serialization of the wire_data list { 1, message }.
std::string failure(StringRef Message) {
  std::string S = "l";
  put8(S, 2);
  S += 'i';
  put8(S, 1);
  S += 's';
  put8(S, Message.size());
  S += Message.str();
  return S;
}

/// The SemaNative answering queries in this thread (in-process calls).
thread_local SemaNative *ActiveNative = nullptr;

int hostQuery(const char *In, unsigned long long N, char **Out,
              unsigned long long *OutN) {
  std::string Answer;
  int Status = 1;
  if (ActiveNative)
    Status = ActiveNative->answerQuery(StringRef(In, N), Answer);
  else
    Answer = "std::meta::native: no native call is running in this thread";
  char *Buf = static_cast<char *>(std::malloc(Answer.size() + 1));
  if (!Buf)
    return 1;
  std::memcpy(Buf, Answer.data(), Answer.size());
  *Out = Buf;
  *OutN = Answer.size();
  return Status;
}

void hostFree(char *P) { std::free(P); }

using HostFn = int (*)(const char *, unsigned long long, char **,
                       unsigned long long *);
using HostFreeFn = void (*)(char *);

void getHost(HostFn *F, HostFreeFn *Free) {
  *F = hostQuery;
  *Free = hostFree;
}
} // namespace

void SemaNative::installInProcessHost() {
  static std::once_flag Once;
  std::call_once(Once, [] {
    // "<process id>:<address of getHost>": native code finds the host there
    // (native_query.h __find_host); a child process inheriting it ignores it.
    std::string V = std::to_string(llvm::sys::Process::getProcessId()) + ":" +
                    llvm::utohexstr(reinterpret_cast<uintptr_t>(&getHost));
#ifdef _WIN32
    _putenv_s("GCPP_NATIVE_HOST", V.c_str());
#else
    ::setenv("GCPP_NATIVE_HOST", V.c_str(), 1);
#endif
  });
}

SemaNative *SemaNative::exchangeActive(SemaNative *N) {
  return std::exchange(ActiveNative, N);
}

//===----------------------------------------------------------------------===//
// Handles
//===----------------------------------------------------------------------===//

uint64_t SemaNative::QueryFrame::add(const APValue &R) {
  if (R.isReflection() && R.getReflection().isNull())
    return 0;
  llvm::FoldingSetNodeID ID;
  R.Profile(ID);
  // Equal token sequences are not the same tokens: their tokens have origins
  // of their own (an argument's token, a fresh one), so each gets a handle.
  if (!R.isReflection() || !R.getReflection().isTokenSequence())
    for (size_t I = 0; I != Handles.size(); ++I)
      if (Keys[I] == ID)
        return (uint64_t(Generation) << 32) | uint64_t(I + 1);
  Handles.push_back(R);
  Keys.push_back(ID);
  return (uint64_t(Generation) << 32) | uint64_t(Handles.size());
}

uint64_t SemaNative::handleFor(const APValue &R, bool ForNextCall) {
  if (ForNextCall) {
    if (!Pending) {
      Pending.emplace();
      Pending->Generation = NextGeneration++;
    }
    return Pending->add(R);
  }
  if (Frames.empty())
    return 0;
  return Frames.back().add(R);
}

const APValue *SemaNative::reflectionOf(uint64_t H) const {
  uint32_t Gen = uint32_t(H >> 32), Index = uint32_t(H);
  auto From = [&](const QueryFrame &F) -> const APValue * {
    if (F.Generation != Gen || Index == 0 || Index > F.Handles.size())
      return nullptr;
    return &F.Handles[Index - 1];
  };
  for (const QueryFrame &F : Frames)
    if (const APValue *V = From(F))
      return V;
  // The call that ended last, while its result is read: after it ended,
  // or inside the call that made it (a call started later has a later
  // generation). A call running now does not see an earlier call's handles.
  if (Ended && (Frames.empty() || Ended->Generation > Frames.back().Generation))
    if (const APValue *V = From(*Ended))
      return V;
  return nullptr;
}

bool SemaNative::reflectionFor(uint64_t H, APValue &R) {
  if (H == ~uint64_t(0)) {
    R = LastWhere;
    return !R.isAbsent();
  }
  if (H == 0) {
    R = APValue(ReflectionValue());
    return true;
  }
  const APValue *V = reflectionOf(H);
  if (!V)
    return false;
  R = *V;
  return true;
}

void SemaNative::beginCallFrame() {
  QueryFrame F;
  if (Pending) {
    F = std::move(*Pending);
    Pending.reset();
  } else {
    F.Generation = NextGeneration++;
  }
  Frames.push_back(std::move(F));
}

void SemaNative::endCallFrame() {
  Ended = std::move(Frames.back());
  Frames.pop_back();
}

void SemaNative::setAnswer(StringRef Bytes) {
  if (!Frames.empty())
    Frames.back().Answer = Bytes.str();
}

//===----------------------------------------------------------------------===//
// Answering
//===----------------------------------------------------------------------===//

/// An expression of type \p T whose value is \p V (a prvalue).
static Expr *constantOf(ASTContext &C, QualType T, const APValue &V,
                        SourceLocation Loc) {
  auto *OVE = new (C) OpaqueValueExpr(Loc, T, VK_PRValue);
  return ConstantExpr::Create(C, OVE, V);
}

/// The class std::meta::<Name>, or null.
static CXXRecordDecl *metaClass(Sema &S, NamespaceDecl *Meta, StringRef Name,
                                SourceLocation Loc) {
  LookupResult R(S, &S.Context.Idents.get(Name), Loc, Sema::LookupTagName);
  R.setAllowHidden(true);
  S.LookupQualifiedName(R, Meta);
  auto *RD = R.getAsSingle<CXXRecordDecl>();
  R.suppressDiagnostics();
  return RD ? RD->getDefinition() : nullptr;
}

/// A call of the function std::meta::<Path> (a member of a class with
/// "c::f") with \p Args, or null.
static Expr *buildMetaCall(Sema &S, NamespaceDecl *Meta, StringRef Path,
                           MutableArrayRef<Expr *> Args, SourceLocation Loc,
                           const TemplateArgumentListInfo *TArgs = nullptr) {
  DeclContext *DC = Meta;
  SmallVector<StringRef, 2> Parts;
  Path.split(Parts, "::");
  for (size_t I = 0; I + 1 < Parts.size(); ++I) {
    CXXRecordDecl *RD = metaClass(S, cast<NamespaceDecl>(DC), Parts[I], Loc);
    if (!RD || I + 2 < Parts.size())
      return nullptr;
    DC = RD;
  }
  LookupResult R(S, &S.Context.Idents.get(Parts.back()), Loc,
                 Sema::LookupOrdinaryName);
  R.setAllowHidden(true);
  S.LookupQualifiedName(R, DC);
  if (R.empty())
    return nullptr;
  R.suppressDiagnostics();
  CXXScopeSpec SS;
  ExprResult Fn =
      TArgs ? S.BuildTemplateIdExpr(SS, SourceLocation(), R,
                                    /*RequiresADL=*/false, TArgs)
            : S.BuildDeclarationNameExpr(SS, R, /*NeedsADL=*/false);
  if (Fn.isInvalid())
    return nullptr;
  ExprResult Call = S.BuildCallExpr(nullptr, Fn.get(), Loc, Args, Loc);
  return Call.isInvalid() ? nullptr : Call.get();
}

/// A call of the member function <Name> of the object \p Base.
static Expr *buildMemberCall(Sema &S, Expr *Base, StringRef Name,
                             MutableArrayRef<Expr *> Args, SourceLocation Loc) {
  CXXScopeSpec SS;
  DeclarationNameInfo NI(&S.Context.Idents.get(Name), Loc);
  ExprResult M = S.BuildMemberReferenceExpr(
      Base, Base->getType(), Loc, /*IsArrow=*/false, SS, SourceLocation(),
      /*FirstQualifierInScope=*/nullptr, NI, /*TemplateArgs=*/nullptr,
      /*S=*/nullptr);
  if (M.isInvalid())
    return nullptr;
  ExprResult Call = S.BuildCallExpr(nullptr, M.get(), Loc, Args, Loc);
  return Call.isInvalid() ? nullptr : Call.get();
}

/// The text of the notes of a failed evaluation (the message of an
/// exception that left the std::meta function, typically).
static std::string notesText(Sema &S, ArrayRef<PartialDiagnosticAt> Notes) {
  std::string Text;
  for (const PartialDiagnosticAt &N : Notes) {
    SmallString<128> Buf;
    N.second.EmitToString(S.getDiagnostics(), Buf);
    if (!Text.empty())
      Text += "; ";
    Text += Buf.str();
  }
  return Text;
}

int SemaNative::answerQuery(StringRef In, std::string &Out) {
  Wire Q;
  const char *P = In.data();
  if (!parseWire(P, In.data() + In.size(), Q) || Q.Kind != 'l' ||
      Q.L.empty() || Q.L[0].Kind != 's') {
    Out = failure("std::meta::native: malformed query");
    return 0;
  }
  if (Frames.empty()) {
    Out = failure("std::meta::native: no native call is running");
    return 0;
  }
  ASTContext &C = S.Context;
  SourceLocation Loc = Frames.back().Loc;
  // Also where <meta> is not visible: a macro call needs no <meta>.
  NamespaceDecl *Meta = S.TokenInjection().literalMetaNamespace();
  if (!Meta) {
    Out = failure("std::meta::native: <meta> is not included where the "
                  "native function is called");
    return 0;
  }
  StringRef Name = Q.L[0].S;
  QualType InfoTy = C.MetaInfoTy;

  auto Reflection = [&](const Wire &W, APValue &R) -> bool {
    uint64_t H = W.asU();
    if (H == 0) {
      R = APValue(ReflectionValue());
      return true;
    }
    const APValue *V = reflectionOf(H);
    if (!V)
      return false;
    R = *V;
    return true;
  };
  const char *Stale = "std::meta::native: a std::meta::native::info used "
                      "after the native call that obtained it ended";

  // The call, as a consteval call at the place of the native call sees it;
  // the arguments are built in the same context (a token argument is a call
  // of a consteval function).
  EnterExpressionEvaluationContext Immediate(
      S, Sema::ExpressionEvaluationContext::ImmediateFunctionContext);
  Sema::SFINAETrap Trap(S);

  SmallVector<Expr *, 4> Args;
  SmallVector<VarDecl *, 1> Lists;
  for (size_t I = 1; I != Q.L.size(); ++I) {
    const Wire &A = Q.L[I];
    if (A.Kind != 'l' || A.L.empty() || A.L[0].Kind != 's') {
      Out = failure("std::meta::native: malformed query");
      return 0;
    }
    StringRef K = A.L[0].S;
    if (K == "h" && A.L.size() == 2) {
      APValue R;
      if (!Reflection(A.L[1], R)) {
        Out = failure(Stale);
        return 0;
      }
      Args.push_back(constantOf(C, InfoTy, R, Loc));
    } else if ((K == "q" || K == "k") && A.L.size() == 2) {
      // A token sequence or a token: the program's value holding the
      // reflection (native_query.h __native_tokens_of, __native_token_of).
      APValue R;
      if (!Reflection(A.L[1], R)) {
        Out = failure("std::meta::native: a std::meta::native::" +
                      std::string(K == "q" ? "token_sequence" : "token") +
                      " used after the native call that obtained it ended");
        return 0;
      }
      Expr *RE = constantOf(C, InfoTy, R, Loc);
      Expr *T = buildMetaCall(S, Meta,
                              K == "q" ? "__native_tokens_of"
                                       : "__native_token_of",
                              MutableArrayRef<Expr *>(RE), Loc);
      if (!T) {
        Out = failure("std::meta::native: <meta> has no token sequences");
        return 0;
      }
      Args.push_back(T);
    } else if (K == "a" && A.L.size() == 3) {
      CXXRecordDecl *AC = metaClass(S, Meta, "access_context", Loc);
      APValue Scope, Desig;
      if (!AC) {
        Out = failure("std::meta::native: no std::meta::access_context");
        return 0;
      }
      if (!Reflection(A.L[1], Scope) || !Reflection(A.L[2], Desig)) {
        Out = failure(Stale);
        return 0;
      }
      APValue V(APValue::UninitStruct(), 0, 2);
      V.getStructField(0) = Scope;
      V.getStructField(1) = Desig;
      Args.push_back(constantOf(C, C.getCanonicalTagType(AC), V, Loc));
    } else if (K == "s" && A.L.size() == 2 && A.L[1].Kind == 's') {
      const std::string &T = A.L[1].S;
      QualType ArrTy = C.getStringLiteralArrayType(C.CharTy, T.size());
      Args.push_back(StringLiteral::Create(C, T, StringLiteralKind::Ordinary,
                                           /*Pascal=*/false, ArrTy, Loc));
    } else if ((K == "i" || K == "u") && A.L.size() == 2) {
      QualType IT = K == "i" ? C.LongLongTy : C.UnsignedLongLongTy;
      llvm::APInt V(C.getIntWidth(IT), K == "i" ? uint64_t(A.L[1].asI())
                                                : A.L[1].asU(),
                    K == "i");
      Args.push_back(IntegerLiteral::Create(C, V, IT, Loc));
    } else if (K == "l" && A.L.size() == 2 && A.L[1].Kind == 'l') {
      // A range: an lvalue of an implicit constexpr const info[N]; no
      // element: std::meta::__native_no_infos{}.
      size_t N = A.L[1].L.size();
      if (!N) {
        CXXRecordDecl *E = metaClass(S, Meta, "__native_no_infos", Loc);
        if (!E) {
          Out = failure("std::meta::native: malformed query");
          return 0;
        }
        Args.push_back(constantOf(C, C.getCanonicalTagType(E),
                                  APValue(APValue::UninitStruct(), 0, 0), Loc));
        continue;
      }
      SmallVector<Expr *, 8> Elts;
      for (size_t J = 0; J != N; ++J) {
        APValue R;
        if (!Reflection(A.L[1].L[J], R)) {
          Out = failure(Stale);
          return 0;
        }
        Elts.push_back(constantOf(C, InfoTy, R, Loc));
      }
      QualType AT = C.getConstantArrayType(InfoTy.withConst(),
                                           llvm::APInt(64, N), nullptr,
                                           ArraySizeModifier::Normal, 0);
      auto *VD = VarDecl::Create(C, C.getTranslationUnitDecl(), Loc, Loc,
                                 &C.Idents.get("__native_query_list"), AT,
                                 C.getTrivialTypeSourceInfo(AT, Loc),
                                 SC_Static);
      VD->setImplicit();
      VD->setConstexpr(true);
      auto *IL = new (C) InitListExpr(C, Loc, Elts, Loc, /*isExplicit=*/false);
      IL->setType(AT);
      VD->setInit(IL);
      SmallVector<PartialDiagnosticAt, 1> Notes;
      sema::EvalProxy Proxy(S);
      if (!VD->checkForConstantInitialization(Notes, Proxy)) {
        Out = failure("std::meta::native: malformed query");
        return 0;
      }
      Proxy.commitEffects();
      Args.push_back(DeclRefExpr::Create(
          C, NestedNameSpecifierLoc(), SourceLocation(), VD,
          /*RefersToEnclosingVariableOrCapture=*/false, Loc, AT, VK_LValue));
    } else {
      Out = failure("std::meta::native: malformed query");
      return 0;
    }
  }

  Expr *Call = nullptr;
  std::string Shown = ("std::meta::" + Name).str();
  QualType Extracted;
  bool Reflect = Name == "reflect_constant" || Name == "reflect_constant_array";
  bool Literal = Name == "__token_literal_value";
  if (Name == "extract" || Literal || Reflect) {
    // extract<T>(r) (4.4): T is named by its spelling in the program
    // (__builtin_ti_native_ref 3); the value crosses with wire<T>. Likewise
    // reflect_constant(v) and reflect_constant_array(r): the type of the
    // value (a std::vector for the array), then the bytes wire<T> wrote.
    auto *TL = Args.empty() ? nullptr : dyn_cast<StringLiteral>(Args[0]);
    if (!TL || Args.size() != 2 || !S.ParseTypeFromStringCallback) {
      Out = failure("std::meta::native: malformed query");
      return 0;
    }
    std::string TypeName = TL->getString().str();
    DiagnosticsEngine &D = S.getDiagnostics();
    bool Suppressed = D.getSuppressAllDiagnostics();
    D.setSuppressAllDiagnostics(true);
    TypeResult TR = S.ParseTypeFromStringCallback(TypeName, "<native type>",
                                                  SourceLocation());
    D.setSuppressAllDiagnostics(Suppressed);
    if (!TR.isInvalid() && TR.get())
      Extracted = Sema::GetTypeFromParser(TR.get());
    if (Extracted.isNull()) {
      Out = failure(("std::meta::native::" + Name + ": '").str() + TypeName +
                    "' is not a type of the program");
      return 0;
    }
    TemplateArgumentListInfo TArgs(Loc, Loc);
    TArgs.addArgument(TemplateArgumentLoc(
        TemplateArgument(Extracted),
        C.getTrivialTypeSourceInfo(Extracted, Loc)));
    if (Reflect) {
      Shown = ("std::meta::" + Name).str();
      Call = buildMetaCall(S, Meta,
                           Name == "reflect_constant"
                               ? "__native_reflect_constant"
                               : "__native_reflect_constant_array",
                           MutableArrayRef<Expr *>(Args).drop_front(), Loc,
                           &TArgs);
      Extracted = QualType();
    } else {
      // extract<T>(r), or gtl::literal_value<T>(token) (17.1): the value
      // crosses with wire<T>.
      Shown = (Literal ? "gtl::literal_value<" : "std::meta::extract<") +
              TypeName + ">";
      Call = buildMetaCall(S, Meta, Name,
                           MutableArrayRef<Expr *>(Args).drop_front(), Loc,
                           &TArgs);
    }
  } else if (Name.starts_with(".")) {
    if (Args.empty()) {
      Out = failure("std::meta::native: malformed query");
      return 0;
    }
    Call = buildMemberCall(S, Args[0], Name.drop_front(),
                           MutableArrayRef<Expr *>(Args).drop_front(), Loc);
    Shown = ("std::meta::access_context::" + Name.drop_front()).str();
  } else {
    Call = buildMetaCall(S, Meta, Name, Args, Loc);
  }
  if (!Call || Trap.hasErrorOccurred()) {
    Out = failure(Shown + " cannot be called with these arguments");
    return 0;
  }
  // __native_answer(call), or the call and __native_answer_void().
  bool Void = Call->getType()->isVoidType();
  Expr *Answer = nullptr;
  {
    SmallVector<Expr *, 1> A;
    if (!Void)
      A.push_back(Call);
    Answer = buildMetaCall(S, Meta,
                           Void                 ? "__native_answer_void"
                           : !Extracted.isNull() ? "__native_answer_wire"
                                                 : "__native_answer",
                           A, Loc);
  }
  if (!Answer || Trap.hasErrorOccurred()) {
    Out = failure(Shown + ": the result cannot be sent to native code");
    return 0;
  }
  Frames.back().Answer.clear();
  SmallVector<Expr *, 2> ToEvaluate;
  if (Void)
    ToEvaluate.push_back(Call);
  ToEvaluate.push_back(Answer);
  sema::MandatedEvaluationOptions EvalOpts;
  EvalOpts.Source = Frames.back().Source;
  for (Expr *E : ToEvaluate) {
    sema::MandatedEvaluation R =
        sema::evaluateMandated(S, E, Expr::ConstantExprKind::Normal, EvalOpts);
    if (!R.isConstant()) {
      std::string Why = notesText(S, R.Notes);
      Out = failure(Why.empty() ? Shown + " failed" : Shown + ": " + Why);
      return 0;
    }
  }
  if (Frames.back().Answer.empty()) {
    Out = failure(Shown + ": no answer");
    return 0;
  }
  Out = std::move(Frames.back().Answer);
  return 0;
}

//===----------------------------------------------------------------------===//
// lookup, depends_on
//===----------------------------------------------------------------------===//

/// The reflection of the declaration \p ND.
static APValue reflectionOfDecl(ASTContext &C, NamedDecl *ND) {
  if (auto *TD = dyn_cast<TypeDecl>(ND))
    return APValue(ReflectionValue::makeType(C.getTypeDeclType(TD)));
  if (auto *TD = dyn_cast<TemplateDecl>(ND))
    return APValue(ReflectionValue::makeTemplate(TemplateName(TD)));
  if (isa<NamespaceDecl, NamespaceAliasDecl, TranslationUnitDecl>(ND))
    return APValue(ReflectionValue::makeNamespace(ND));
  if (auto *VD = dyn_cast<ValueDecl>(ND))
    return APValue(ReflectionValue::makeDeclaration(VD));
  return APValue();
}

bool SemaNative::lookup(const APValue &Scope, StringRef Name, APValue &Result,
                        std::string &Error) {
  ASTContext &C = S.Context;
  // The scope: a namespace, a class or a function.
  DeclContext *DC = nullptr;
  if (Scope.isReflection()) {
    const ReflectionValue &RV = Scope.getReflection();
    if (RV.isNamespace())
      DC = const_cast<DeclContext *>(
          dyn_cast<DeclContext>(RV.castAsNamespace()));
    else if (RV.isType())
      DC = RV.castAsType()->getAsCXXRecordDecl();
    else if (RV.isDeclaration())
      DC = const_cast<DeclContext *>(
          dyn_cast<DeclContext>(RV.castAsDeclaration()));
  }
  if (!DC) {
    Error = "std::meta::lookup: the scope is not a namespace, class or "
            "function";
    return false;
  }
  Name = Name.trim();
  bool Global = Name.consume_front("::");
  SmallVector<StringRef, 4> Parts;
  Name.split(Parts, "::");
  for (StringRef &P : Parts) {
    P = P.trim();
    if (P.empty() || !llvm::all_of(P, [](char Ch) {
          return isAlphanumeric(Ch) || Ch == '_' || Ch == '$';
        }) || isDigit(P[0])) {
      Error = ("std::meta::lookup: '" + Name +
               "' is not a name (a template-id is given as tokens)")
                  .str();
      return false;
    }
  }
  SourceLocation Loc = Frames.empty() ? SourceLocation() : Frames.back().Loc;
  NamedDecl *Found = nullptr;
  for (size_t I = 0; I != Parts.size(); ++I) {
    LookupResult R(S, &C.Idents.get(Parts[I]), Loc, Sema::LookupOrdinaryName);
    R.suppressDiagnostics();
    if (I == 0 && !Global) {
      // As written in the scope: the scope, then the enclosing ones.
      for (DeclContext *Ctx = DC; Ctx && R.empty(); Ctx = Ctx->getParent())
        if (!isa<LinkageSpecDecl, ExportDecl>(Ctx))
          S.LookupQualifiedName(R, Ctx);
    } else {
      DeclContext *In = I == 0 ? C.getTranslationUnitDecl()
                               : dyn_cast<DeclContext>(Found);
      if (auto *NA = dyn_cast_if_present<NamespaceAliasDecl>(Found))
        In = NA->getNamespace();
      if (auto *TD = dyn_cast_if_present<TypedefNameDecl>(Found))
        In = TD->getUnderlyingType()->getAsCXXRecordDecl();
      if (!In) {
        Error = ("std::meta::lookup: '" + Parts[I - 1] +
                 "' is not a namespace or class")
                    .str();
        return false;
      }
      S.LookupQualifiedName(R, In);
    }
    if (R.empty()) {
      Result = APValue(ReflectionValue());
      return true;
    }
    if (R.isAmbiguous() || !R.isSingleResult()) {
      Error = ("std::meta::lookup: '" + Name +
               "' does not name one entity (ambiguous or overloaded)")
                  .str();
      return false;
    }
    Found = R.getFoundDecl()->getUnderlyingDecl();
  }
  Result = reflectionOfDecl(C, Found);
  if (Result.isAbsent()) {
    Error = ("std::meta::lookup: '" + Name + "' names nothing reflectable")
                .str();
    return false;
  }
  return true;
}

void SemaNative::dependsOn(StringRef Path) {
  Preprocessor &PP = S.getPreprocessor();
  PPCallbacks *CB = PP.getPPCallbacks();
  if (!CB)
    return;
  FileManager &FM = S.getSourceManager().getFileManager();
  if (OptionalFileEntryRef F = FM.getOptionalFileRef(Path))
    CB->HasEmbed(SourceLocation(), Path, /*IsAngled=*/false, *F);
  else
    CB->FileNotFound(Path);
}
