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
//  A query names a std::meta function; the compiler answers it directly,
//  with the metafunction builtin that implements the function (the
//  evaluators' own core, meta::evaluateDirect), and encodes the result here.
//  Nothing is evaluated. The rows of native_queries.def give the kind of
//  each result; a row whose function is one builtin of the same name needs
//  no binding of its own.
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
#include "clang/AST/MetaDirect.h"
#include "clang/AST/TokenSequence.h"
#include "clang/Basic/Builtins.h"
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
#include <functional>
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

/// extract<T>, reflect_constant(v), reflect_constant_array and
/// literal_value: by evaluation, until values of the program's types are
/// encoded directly (answerQuery).
int SemaNative::answerByEvaluation(StringRef In, std::string &Out) {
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
// Answering directly (4.4: "the compiler answers a query directly, with the
// same compiler code that implements the std::meta function")
//===----------------------------------------------------------------------===//
//
// A query is decoded into values, the metafunction builtin that implements
// the std::meta function is called on them (meta::evaluateDirect, the
// evaluators' own core), and the result is encoded here. Nothing is
// evaluated: no call is built, no expression is checked or constant-
// evaluated. The bindings come from the table native_queries.def (its rows
// give the kind of each result); a row whose std::meta function is one
// builtin of the same name needs nothing more, the others are below.

namespace {

/// A decoded argument of a query (native_query.h: "h", "a", "s", "i", "u",
/// "l", "q", "k").
struct QArg {
  char K = 0;
  APValue R, R2;
  std::string S;
  long long I = 0;
  unsigned long long U = 0;
  std::vector<APValue> List;
};

/// The kinds of results (native_queries.def), and the ones beyond it.
enum class RK {
  info, bool_, size, text, infos, access, offset, location, operator_,
  ordering, void_, tokens, token, enum_, pairs_info_tokens, pairs_text,
  token_seqs
};

/// The wire encoding of an answer (wire.h __serialize).
class Enc {
public:
  std::string S;
  void list(size_t N) {
    S += 'l';
    put8(S, N);
  }
  void str(StringRef T) {
    S += 's';
    put8(S, T.size());
    S += T.str();
  }
  void i(long long V) {
    S += 'i';
    put8(S, (unsigned long long)V);
  }
  void u(unsigned long long V) {
    S += 'u';
    put8(S, V);
  }
};

} // namespace

/// The state of answering one query.
class SemaNative::DirectQuery {
public:
  Sema &S;
  SemaNative &N;
  ASTContext &C;
  SourceLocation Loc;
  sema::EvalProxy Proxy;
  std::string Error;
  Enc Out;

  DirectQuery(Sema &S, SemaNative &N, SourceLocation Loc, InjectionSource Src)
      : S(S), N(N), C(S.Context), Loc(Loc), Proxy(S, Src) {}

  /// A placeholder of type \p T for an argument (never evaluated).
  const Expr *placeholder(QualType T) {
    Expr *&E = N.Placeholders[T.getAsOpaquePtr()];
    if (!E)
      E = new (C) OpaqueValueExpr(SourceLocation(), T, VK_PRValue);
    return E;
  }
  meta::DirectArg info(const APValue &R) {
    return {placeholder(C.MetaInfoTy), R, nullptr};
  }
  meta::DirectArg integer(QualType T, uint64_t V) {
    T = T.isNull() ? C.LongLongTy : T;
    llvm::APSInt I(C.getIntWidth(T), !T->isSignedIntegerOrEnumerationType());
    I = V;
    return {placeholder(T), APValue(I), nullptr};
  }
  meta::DirectArg array(QualType Elt, std::vector<APValue> &A) {
    // A pointer that is not null; the elements are read through \p A.
    return {placeholder(C.getPointerType(Elt.withConst())),
            APValue(APValue::LValueBase(), CharUnits::Zero(),
                    APValue::NoLValuePath(), /*IsNullPtr=*/false),
            &A};
  }
  meta::DirectArg nullPointer(QualType Elt) {
    return {placeholder(C.getPointerType(Elt)),
            APValue(APValue::LValueBase(), CharUnits::Zero(),
                    APValue::NoLValuePath(), /*IsNullPtr=*/true),
            nullptr};
  }
  static std::vector<APValue> chars(StringRef T, QualType CharTy, ASTContext &C) {
    std::vector<APValue> V;
    V.reserve(T.size());
    unsigned W = C.getIntWidth(CharTy);
    for (char Ch : T)
      V.push_back(APValue(llvm::APSInt(llvm::APInt(W, (unsigned char)Ch),
                                       /*isUnsigned=*/true)));
    return V;
  }

  /// Calls the builtin \p ID; its result type is its prototype's.
  bool call(unsigned ID, ArrayRef<meta::DirectArg> Args, APValue &Result) {
    ASTContext::GetBuiltinTypeError E;
    QualType FT = C.GetBuiltinType(ID, E);
    QualType RT = FT.isNull() ? C.VoidTy
                              : FT->castAs<FunctionType>()->getReturnType();
    return meta::evaluateDirect(C, Proxy, ID, RT, Loc, Args, Result, Error);
  }
  bool callInfo(unsigned ID, ArrayRef<meta::DirectArg> Args, APValue &R) {
    return call(ID, Args, R);
  }
  bool callInt(unsigned ID, ArrayRef<meta::DirectArg> Args, int64_t &V) {
    APValue R;
    if (!call(ID, Args, R))
      return false;
    V = R.getInt().getExtValue();
    return true;
  }
  bool callText(unsigned ID, ArrayRef<meta::DirectArg> Args,
                std::optional<std::string> &T) {
    APValue R;
    if (!call(ID, Args, R))
      return false;
    T = meta::staticStringOf(R);
    return true;
  }

  uint64_t handle(const APValue &R) { return N.handleFor(R, false); }
  TemplateDecl *stdTemplate(StringRef Name) {
    return N.lookupTemplate(("std::" + Name).str(), Loc);
  }

  // The encoded values (__native_encode).
  void encInfo(const APValue &R, char K = 'h') {
    Out.list(2);
    Out.str(StringRef(&K, 1));
    Out.u(handle(R));
  }
  void encU(unsigned long long V) {
    Out.list(2);
    Out.str("u");
    Out.u(V);
  }
  void encI(long long V) {
    Out.list(2);
    Out.str("i");
    Out.i(V);
  }
  void encText(StringRef T) {
    Out.list(2);
    Out.str("s");
    Out.str(T);
  }
  void encInfos(ArrayRef<APValue> L) {
    Out.list(2);
    Out.str("l");
    Out.list(L.size());
    for (const APValue &R : L)
      Out.u(handle(R));
  }
  void encVoid() {
    Out.list(1);
    Out.str("v");
  }
  void encAccess(const APValue &Scope, const APValue &Desig) {
    Out.list(3);
    Out.str("a");
    Out.u(handle(Scope));
    Out.u(handle(Desig));
  }

  /// Encodes \p R, the result of a builtin, as a result of kind \p K.
  bool encode(RK K, const APValue &R) {
    switch (K) {
    case RK::info:
      encInfo(R);
      return true;
    case RK::tokens:
      encInfo(R, 'q');
      return true;
    case RK::token:
      encInfo(R, 'k');
      return true;
    case RK::bool_:
    case RK::size:
      encU(R.getInt().getZExtValue());
      return true;
    case RK::operator_:
    case RK::enum_:
      encI(R.getInt().getExtValue());
      return true;
    case RK::ordering: {
      int64_t V = R.getInt().getExtValue();
      encI(V < 0 ? -1 : V > 0 ? 1 : 0);
      return true;
    }
    case RK::text: {
      std::optional<std::string> T = meta::staticStringOf(R);
      if (!T)
        return false;
      encText(*T);
      return true;
    }
    case RK::void_:
      encVoid();
      return true;
    default:
      return false;
    }
  }
};

namespace {

using Binding = std::function<bool(SemaNative::DirectQuery &Q,
                                   ArrayRef<QArg> A, RK K)>;

/// The builtin named \p Name ("__builtin_meta_type_of"), or 0.
unsigned builtinID(ASTContext &C, StringRef Name) {
  return C.Idents.get(Name).getBuiltinID();
}

/// The arguments of the builtin \p ID from the query's: each parameter takes
/// the next value (an access_context is two reflections, a range a pointer
/// and a count, text a pointer and a length); a missing trailing integer is
/// 0 (a defaulted parameter of the std::meta function).
bool flatten(SemaNative::DirectQuery &Q, unsigned ID, ArrayRef<QArg> A,
             SmallVectorImpl<meta::DirectArg> &Out,
             std::vector<std::vector<APValue>> &Arrays) {
  ASTContext &C = Q.C;
  ASTContext::GetBuiltinTypeError E;
  QualType FT = C.GetBuiltinType(ID, E);
  const auto *FPT = FT.isNull() ? nullptr : FT->getAs<FunctionProtoType>();
  if (!FPT)
    return false;
  // The values in order: reflections, integers, arrays.
  struct Val {
    enum { Info, Int, Arr, Text } K;
    APValue R;
    uint64_t I = 0;
    size_t Index = 0;
  };
  SmallVector<Val, 8> Vals;
  Arrays.reserve(A.size());
  for (const QArg &X : A) {
    switch (X.K) {
    case 'h':
    case 'q':
    case 'k':
      Vals.push_back({Val::Info, X.R});
      break;
    case 'a':
      Vals.push_back({Val::Info, X.R});
      Vals.push_back({Val::Info, X.R2});
      break;
    case 'i':
    case 'u':
      Vals.push_back({Val::Int, APValue(), X.U});
      break;
    case 'l':
      Arrays.push_back(X.List);
      Vals.push_back({Val::Arr, APValue(), 0, Arrays.size() - 1});
      Vals.push_back({Val::Int, APValue(), X.List.size()});
      break;
    case 's':
      Arrays.push_back(SemaNative::DirectQuery::chars(X.S, C.CharTy, C));
      Vals.push_back({Val::Text, APValue(), 0, Arrays.size() - 1});
      Vals.push_back({Val::Int, APValue(), X.S.size()});
      break;
    default:
      return false;
    }
  }
  size_t Next = 0;
  for (QualType P : FPT->getParamTypes()) {
    P = P.getCanonicalType();
    if (P->isPointerType()) {
      QualType Elt = P->getPointeeType().getUnqualifiedType();
      if (Next < Vals.size() &&
          (Vals[Next].K == Val::Arr || Vals[Next].K == Val::Text)) {
        Out.push_back(Q.array(Elt, Arrays[Vals[Next].Index]));
        ++Next;
        continue;
      }
      Out.push_back(Q.nullPointer(Elt));
      continue;
    }
    if (C.hasSameType(P, C.MetaInfoTy)) {
      if (Next >= Vals.size() || Vals[Next].K != Val::Info)
        return false;
      Out.push_back(Q.info(Vals[Next++].R));
      continue;
    }
    if (P->isIntegralOrEnumerationType()) {
      if (Next < Vals.size() && Vals[Next].K == Val::Int) {
        Out.push_back(Q.integer(P, Vals[Next++].I));
        continue;
      }
      if (Next == Vals.size()) {
        Out.push_back(Q.integer(P, 0));
        continue;
      }
      return false;
    }
    return false;
  }
  return Next == Vals.size();
}

/// A row whose std::meta function is the builtin of the same name.
Binding same(unsigned ID) {
  return [ID](SemaNative::DirectQuery &Q, ArrayRef<QArg> A, RK K) {
    SmallVector<meta::DirectArg, 6> Args;
    std::vector<std::vector<APValue>> Arrays;
    if (!flatten(Q, ID, A, Args, Arrays)) {
      Q.Error = "cannot be called with these arguments";
      return false;
    }
    APValue R;
    if (!Q.call(ID, Args, R))
      return false;
    if (!Q.encode(K, R)) {
      Q.Error = "the result cannot be sent to native code";
      return false;
    }
    return true;
  };
}

/// Every reflection among the arguments, ranges flattened (the type traits
/// take their types as one array).
std::vector<APValue> allInfos(ArrayRef<QArg> A) {
  std::vector<APValue> V;
  for (const QArg &X : A) {
    if (X.K == 'h')
      V.push_back(X.R);
    else if (X.K == 'l')
      V.insert(V.end(), X.List.begin(), X.List.end());
  }
  return V;
}

bool trait(SemaNative::DirectQuery &Q, unsigned Kind, std::vector<APValue> Ts,
           bool &Value) {
  int64_t V = 0;
  meta::DirectArg Args[] = {
      Q.integer(Q.C.UnsignedIntTy, Kind),
      Q.array(Q.C.MetaInfoTy, Ts),
      Q.integer(Q.C.getSizeType(), Ts.size())};
  if (!Q.callInt(Builtin::BI__builtin_meta_type_trait, Args, V))
    return false;
  Value = V != 0;
  return true;
}

bool transform(SemaNative::DirectQuery &Q, StringRef Name, const APValue &T,
               APValue &R) {
  std::optional<unsigned> K = meta::typeTransformKind(Name);
  if (!K) {
    Q.Error = ("no type transformation " + Name).str();
    return false;
  }
  meta::DirectArg Args[] = {Q.integer(Q.C.UnsignedIntTy, *K), Q.info(T)};
  return Q.callInfo(Builtin::BI__builtin_meta_type_transform, Args, R);
}

Binding traitRow(unsigned Kind) {
  return [Kind](SemaNative::DirectQuery &Q, ArrayRef<QArg> A, RK) {
    bool V = false;
    if (!trait(Q, Kind, allInfos(A), V))
      return false;
    Q.encU(V);
    return true;
  };
}

Binding transformRow(unsigned Kind) {
  return [Kind](SemaNative::DirectQuery &Q, ArrayRef<QArg> A, RK) {
    if (A.size() != 1 || A[0].K != 'h') {
      Q.Error = "cannot be called with these arguments";
      return false;
    }
    meta::DirectArg Args[] = {Q.integer(Q.C.UnsignedIntTy, Kind),
                              Q.info(A[0].R)};
    APValue R;
    if (!Q.callInfo(Builtin::BI__builtin_meta_type_transform, Args, R))
      return false;
    Q.encInfo(R);
    return true;
  };
}

/// The reflections a member query (meta::MemberQuery) gives for \p R in the
/// access context (\p Scope, \p Desig): __builtin_meta_members_gather, once
/// for the count, once for the reflections.
bool gather(SemaNative::DirectQuery &Q, const APValue &R, unsigned Query,
            const APValue &Scope, const APValue &Desig,
            std::vector<APValue> &Out, bool CountOnly = false) {
  ASTContext &C = Q.C;
  int64_t N = 0;
  {
    meta::DirectArg Args[] = {Q.nullPointer(C.MetaInfoTy),
                              Q.integer(C.getSizeType(), 0),
                              Q.info(R),
                              Q.integer(C.UnsignedIntTy, Query),
                              Q.info(Scope),
                              Q.info(Desig)};
    if (!Q.callInt(Builtin::BI__builtin_meta_members_gather, Args, N))
      return false;
  }
  Out.assign(N, APValue());
  if (CountOnly || !N)
    return true;
  meta::DirectArg Args[] = {Q.array(C.MetaInfoTy, Out),
                            Q.integer(C.getSizeType(), N),
                            Q.info(R),
                            Q.integer(C.UnsignedIntTy, Query),
                            Q.info(Scope),
                            Q.info(Desig)};
  int64_t Ignored;
  return Q.callInt(Builtin::BI__builtin_meta_members_gather, Args, Ignored);
}

Binding gatherRow(unsigned Query) {
  return [Query](SemaNative::DirectQuery &Q, ArrayRef<QArg> A, RK) {
    if (A.empty() || A[0].K != 'h') {
      Q.Error = "cannot be called with these arguments";
      return false;
    }
    APValue Scope{ReflectionValue()}, Desig{ReflectionValue()};
    if (A.size() == 2 && A[1].K == 'a') {
      Scope = A[1].R;
      Desig = A[1].R2;
    } else if (A.size() == 2 && A[1].K == 'h') {
      // annotations_of_with_type(r, type).
      Desig = A[1].R;
    } else if (A.size() != 1) {
      Q.Error = "cannot be called with these arguments";
      return false;
    }
    std::vector<APValue> L;
    if (!gather(Q, A[0].R, Query, Scope, Desig, L))
      return false;
    Q.encInfos(L);
    return true;
  };
}

/// has_inaccessible_*: the query yields more without the access check.
Binding inaccessibleRow(unsigned Query) {
  return [Query](SemaNative::DirectQuery &Q, ArrayRef<QArg> A, RK) {
    if (A.size() != 2 || A[0].K != 'h' || A[1].K != 'a') {
      Q.Error = "cannot be called with these arguments";
      return false;
    }
    APValue Null{ReflectionValue()};
    std::vector<APValue> All, Seen;
    if (!gather(Q, A[0].R, Query, Null, Null, All, true) ||
        !gather(Q, A[0].R, Query, A[1].R, A[1].R2, Seen, true))
      return false;
    Q.encU(All.size() != Seen.size());
    return true;
  };
}

/// The traits <meta> defines through another trait (types.h): the trait
/// \p Base of T and the types \p Args gives.
Binding derivedTrait(StringRef Base,
                     std::function<bool(SemaNative::DirectQuery &,
                                        const APValue &,
                                        std::vector<APValue> &)>
                         Args) {
  return [Base = Base.str(), Args](SemaNative::DirectQuery &Q,
                                   ArrayRef<QArg> A, RK) {
    if (A.size() != 1 || A[0].K != 'h') {
      Q.Error = "cannot be called with these arguments";
      return false;
    }
    std::optional<unsigned> K = meta::typeTraitKind(Base);
    std::vector<APValue> Ts;
    if (!K) {
      Q.Error = "no type trait " + Base;
      return false;
    }
    if (!Args(Q, A[0].R, Ts))
      return false;
    bool V = false;
    if (!trait(Q, *K, Ts, V))
      return false;
    Q.encU(V);
    return true;
  };
}

/// T, then const T& / T&& (the constructible traits).
auto constructFrom(StringRef How) {
  return [How = How.str()](SemaNative::DirectQuery &Q, const APValue &T,
                           std::vector<APValue> &Ts) {
    Ts.push_back(T);
    if (How == "default")
      return true;
    APValue X;
    if (How == "copy") {
      APValue CT;
      if (!transform(Q, "add_const", T, CT) ||
          !transform(Q, "add_lvalue_reference", CT, X))
        return false;
    } else if (!transform(Q, "add_rvalue_reference", T, X)) {
      return false;
    }
    Ts.push_back(X);
    return true;
  };
}

/// T&, then const T& / T&& (the assignable traits).
auto assignFrom(StringRef How) {
  return [How = How.str()](SemaNative::DirectQuery &Q, const APValue &T,
                           std::vector<APValue> &Ts) {
    APValue L, X;
    if (!transform(Q, "add_lvalue_reference", T, L))
      return false;
    Ts.push_back(L);
    if (How == "copy") {
      APValue CT;
      if (!transform(Q, "add_const", T, CT) ||
          !transform(Q, "add_lvalue_reference", CT, X))
        return false;
    } else if (!transform(Q, "add_rvalue_reference", T, X)) {
      return false;
    }
    Ts.push_back(X);
    return true;
  };
}

/// The template ::std::<Name>, as a reflection.
bool stdTemplate(SemaNative::DirectQuery &Q, StringRef Name, APValue &R) {
  TemplateDecl *TD = Q.stdTemplate(Name);
  if (!TD) {
    Q.Error = ("std::" + Name + " is not declared (include its header)").str();
    return false;
  }
  R = APValue(ReflectionValue::makeTemplate(TemplateName(TD)));
  return true;
}

/// substitute(^^std::<Name>, Args) (__builtin_meta_substitute).
bool substituteStd(SemaNative::DirectQuery &Q, StringRef Name,
                   std::vector<APValue> Args, APValue &R) {
  APValue T;
  if (!stdTemplate(Q, Name, T))
    return false;
  meta::DirectArg A[] = {Q.info(T), Q.array(Q.C.MetaInfoTy, Args),
                         Q.integer(Q.C.getSizeType(), Args.size())};
  return Q.callInfo(Builtin::BI__builtin_meta_substitute, A, R);
}

/// The value of the variable \p R reflects (a specialization substitute
/// gave): the value its instantiation computed (extract).
bool variableValue(SemaNative::DirectQuery &Q, const APValue &R,
                   APValue &V) {
  const auto *VD = R.isReflection() && R.getReflection().isDeclaration()
                       ? dyn_cast<VarDecl>(R.getReflection().castAsDeclaration())
                       : nullptr;
  const APValue *Val = VD ? VD->getEvaluatedValue() : nullptr;
  if (!Val) {
    Q.Error = "the value is not known";
    return false;
  }
  V = *Val;
  return true;
}

/// A row of <meta> defined as substitute into a standard template (types.h):
/// the arguments are \p Leading reflections of the query's, then a range.
/// \p Result: "type" (dealias the result), "bool" or "size" (its value).
Binding substituteRow(StringRef Templ, StringRef Result, bool IndexFirst = false) {
  return [Templ = Templ.str(), Result = Result.str(),
          IndexFirst](SemaNative::DirectQuery &Q, ArrayRef<QArg> A, RK) {
    std::vector<APValue> Args;
    if (IndexFirst) {
      // tuple_element(i, T): reflect_constant(i), T.
      if (A.size() != 2 || (A[0].K != 'i' && A[0].K != 'u') || A[1].K != 'h') {
        Q.Error = "cannot be called with these arguments";
        return false;
      }
      APValue I;
      meta::DirectArg RA[] = {Q.integer(Q.C.getSizeType(), A[0].U)};
      if (!Q.callInfo(Builtin::BI__builtin_meta_reflect_constant, RA, I))
        return false;
      Args = {I, A[1].R};
    } else {
      Args = allInfos(A);
    }
    APValue R;
    if (!substituteStd(Q, Templ, Args, R))
      return false;
    if (Result == "type") {
      meta::DirectArg DA[] = {Q.info(R)};
      APValue T;
      if (!Q.callInfo(Builtin::BI__builtin_meta_dealias, DA, T))
        return false;
      Q.encInfo(T);
      return true;
    }
    APValue V;
    if (!variableValue(Q, R, V))
      return false;
    if (!V.isInt()) {
      Q.Error = "the value is not an integer";
      return false;
    }
    Q.encU(V.getInt().getZExtValue());
    return true;
  };
}

/// A __builtin_ti_* row: the builtin with \p Sel first, then the query's
/// arguments (flattened as for the builtins of std::meta).
Binding selected(unsigned ID, std::vector<int64_t> Sel, RK Kind,
                 std::function<bool(int64_t)> Check = nullptr,
                 StringRef CheckMessage = "") {
  return [=, Msg = CheckMessage.str()](SemaNative::DirectQuery &Q,
                                       ArrayRef<QArg> A, RK) {
    ASTContext &C = Q.C;
    SmallVector<meta::DirectArg, 8> Args;
    std::vector<std::vector<APValue>> Arrays;
    Arrays.reserve(A.size());
    for (int64_t S : Sel)
      Args.push_back(Q.integer(C.IntTy, S));
    for (const QArg &X : A) {
      switch (X.K) {
      case 'h':
      case 'q':
      case 'k':
        Args.push_back(Q.info(X.R));
        break;
      case 'a':
        Args.push_back(Q.info(X.R));
        Args.push_back(Q.info(X.R2));
        break;
      case 'i':
        Args.push_back(Q.integer(C.LongLongTy, X.U));
        break;
      case 'u':
        Args.push_back(Q.integer(C.getSizeType(), X.U));
        break;
      case 's':
        Arrays.push_back(SemaNative::DirectQuery::chars(X.S, C.CharTy, C));
        Args.push_back(Q.array(C.CharTy, Arrays.back()));
        Args.push_back(Q.integer(C.getSizeType(), X.S.size()));
        break;
      default:
        Q.Error = "cannot be called with these arguments";
        return false;
      }
    }
    APValue R;
    if (!Q.call(ID, Args, R))
      return false;
    if (Check && !Check(R.isInt() ? R.getInt().getExtValue() : 0)) {
      Q.Error = Msg;
      return false;
    }
    if (Kind == RK::bool_ && R.isInt()) {
      Q.encU(R.getInt().getExtValue() != 0);
      return true;
    }
    if (!Q.encode(Kind, R)) {
      // A text result: a null pointer is an error of the query.
      Q.Error = Msg.empty() ? "the result cannot be sent to native code" : Msg;
      return false;
    }
    return true;
  };
}

/// One of the token_sequence operations native code asks for
/// (native_query.h __native_tokens_*): token_seq, token_query, with the
/// checks token_sequence.h makes.
bool tokenSize(SemaNative::DirectQuery &Q, const APValue &S, int64_t &N) {
  meta::DirectArg A[] = {Q.integer(Q.C.IntTy, 0), Q.info(S)};
  return Q.callInt(Builtin::BI__builtin_ti_token_query, A, N);
}

bool tokenSub(SemaNative::DirectQuery &Q, const APValue &S, uint64_t Pos,
              uint64_t N, APValue &R) {
  meta::DirectArg A[] = {Q.integer(Q.C.IntTy, 3), Q.info(S),
                         Q.integer(Q.C.getSizeType(), Pos),
                         Q.integer(Q.C.getSizeType(), N)};
  return Q.callInfo(Builtin::BI__builtin_ti_token_seq, A, R);
}

bool tokenCat(SemaNative::DirectQuery &Q, const APValue &L, const APValue &R,
              APValue &Out) {
  meta::DirectArg A[] = {Q.integer(Q.C.IntTy, 2), Q.info(L), Q.info(R)};
  return Q.callInfo(Builtin::BI__builtin_ti_token_seq, A, Out);
}

bool tokenize(SemaNative::DirectQuery &Q, StringRef Text, APValue &R) {
  std::vector<APValue> Cs = SemaNative::DirectQuery::chars(Text, Q.C.CharTy, Q.C);
  meta::DirectArg A[] = {Q.integer(Q.C.IntTy, 10), Q.array(Q.C.CharTy, Cs),
                         Q.integer(Q.C.getSizeType(), Text.size())};
  return Q.callInfo(Builtin::BI__builtin_ti_token_seq, A, R);
}

bool tokenEquals(const APValue &A, const APValue &B) {
  return A.isReflection() && B.isReflection() &&
         A.getReflection() == B.getReflection();
}

/// The punctuator of the token \p T, or -1 (token_query 3).
bool punctuatorOf(SemaNative::DirectQuery &Q, const APValue &T, int64_t &P) {
  meta::DirectArg A[] = {Q.integer(Q.C.IntTy, 3), Q.info(T)};
  return Q.callInt(Builtin::BI__builtin_ti_token_query, A, P);
}

const llvm::StringMap<Binding> &customBindings() {
  using Q_ = SemaNative::DirectQuery;
  static const llvm::StringMap<Binding> M = [] {
    llvm::StringMap<Binding> M;
    auto Bad = [](Q_ &Q) {
      Q.Error = "cannot be called with these arguments";
      return false;
    };
    // Members and access (members.h, params.h, annotations.h, access.h).
    M["members_of"] = gatherRow(0);
    M["bases_of"] = gatherRow(1);
    M["static_data_members_of"] = gatherRow(2);
    M["nonstatic_data_members_of"] = gatherRow(3);
    M["subobjects_of"] = gatherRow(4);
    M["enumerators_of"] = gatherRow(5);
    M["template_arguments_of"] = gatherRow(6);
    M["parameters_of"] = gatherRow(7);
    M["annotations_of"] = gatherRow(8);
    M["annotations_of_with_type"] = gatherRow(8);
    M["has_inaccessible_bases"] = inaccessibleRow(1);
    M["has_inaccessible_nonstatic_data_members"] = inaccessibleRow(3);
    M["has_inaccessible_subobjects"] = inaccessibleRow(4);

    // Traits <meta> defines through others (types.h).
    for (StringRef P : {"", "trivially_", "nothrow_"}) {
      std::string Base = ("is_" + P + "constructible_type").str();
      std::string BaseA = ("is_" + P + "assignable_type").str();
      M[("is_" + P + "default_constructible_type").str()] =
          derivedTrait(Base, constructFrom("default"));
      M[("is_" + P + "copy_constructible_type").str()] =
          derivedTrait(Base, constructFrom("copy"));
      M[("is_" + P + "move_constructible_type").str()] =
          derivedTrait(Base, constructFrom("move"));
      M[("is_" + P + "copy_assignable_type").str()] =
          derivedTrait(BaseA, assignFrom("copy"));
      M[("is_" + P + "move_assignable_type").str()] =
          derivedTrait(BaseA, assignFrom("move"));
    }
    M["is_swappable_with_type"] = substituteRow("is_swappable_with_v", "bool");
    M["is_swappable_type"] = substituteRow("is_swappable_v", "bool");
    M["is_nothrow_swappable_with_type"] =
        substituteRow("is_nothrow_swappable_with_v", "bool");
    M["is_nothrow_swappable_type"] =
        substituteRow("is_nothrow_swappable_v", "bool");
    M["is_invocable_type"] = substituteRow("is_invocable_v", "bool");
    M["is_invocable_r_type"] = substituteRow("is_invocable_r_v", "bool");
    M["is_nothrow_invocable_type"] =
        substituteRow("is_nothrow_invocable_v", "bool");
    M["is_nothrow_invocable_r_type"] =
        substituteRow("is_nothrow_invocable_r_v", "bool");
    M["unwrap_reference"] = substituteRow("unwrap_reference_t", "type");
    M["unwrap_ref_decay"] = substituteRow("unwrap_ref_decay_t", "type");
    M["common_type"] = substituteRow("common_type_t", "type");
    M["common_reference"] = substituteRow("common_reference_t", "type");
    M["invoke_result"] = substituteRow("invoke_result_t", "type");
    M["tuple_size"] = substituteRow("tuple_size_v", "size");
    M["variant_size"] = substituteRow("variant_size_v", "size");
    M["tuple_element"] = substituteRow("tuple_element_t", "type", true);
    M["variant_alternative"] =
        substituteRow("variant_alternative_t", "type", true);

    // The scope of the call (scope.h).
    auto Scope = [](Q_ &Q, APValue &S) {
      return Q.callInfo(Builtin::BI__builtin_meta_access_context,
                        ArrayRef<meta::DirectArg>(), S);
    };
    auto Pred = [](Q_ &Q, unsigned ID, const APValue &R, bool &V) {
      int64_t X = 0;
      meta::DirectArg A[] = {Q.info(R)};
      if (!Q.callInt(ID, A, X))
        return false;
      V = X != 0;
      return true;
    };
    auto Parent = [](Q_ &Q, const APValue &R, APValue &P) {
      meta::DirectArg A[] = {Q.info(R)};
      return Q.callInfo(Builtin::BI__builtin_meta_parent_of, A, P);
    };
    M["current_function"] = [=](Q_ &Q, ArrayRef<QArg> A, RK) {
      APValue S;
      bool F = false;
      if (!A.empty())
        return Bad(Q);
      if (!Scope(Q, S) || !Pred(Q, Builtin::BI__builtin_meta_is_function, S, F))
        return false;
      if (!F) {
        Q.Error = "current scope does not represent a function";
        return false;
      }
      Q.encInfo(S);
      return true;
    };
    M["current_class"] = [=](Q_ &Q, ArrayRef<QArg> A, RK) {
      APValue S;
      bool F = false, Mem = false, T = false;
      if (!A.empty())
        return Bad(Q);
      if (!Scope(Q, S) || !Pred(Q, Builtin::BI__builtin_meta_is_function, S, F))
        return false;
      if (F && (!Pred(Q, Builtin::BI__builtin_meta_is_class_member, S, Mem)))
        return false;
      if (F && Mem && !Parent(Q, S, S))
        return false;
      if (!Pred(Q, Builtin::BI__builtin_meta_is_type, S, T))
        return false;
      if (T) {
        std::optional<unsigned> K = meta::typeTraitKind("is_class_type");
        if (!K || !trait(Q, *K, {S}, T))
          return false;
      }
      if (!T) {
        Q.Error = "current scope does not represent a class nor a member "
                  "function";
        return false;
      }
      Q.encInfo(S);
      return true;
    };
    M["current_namespace"] = [=](Q_ &Q, ArrayRef<QArg> A, RK) {
      APValue S;
      bool NS = false;
      if (!A.empty() || !Scope(Q, S))
        return A.empty() ? false : Bad(Q);
      while (true) {
        if (!Pred(Q, Builtin::BI__builtin_meta_is_namespace, S, NS))
          return false;
        if (NS)
          break;
        if (!Parent(Q, S, S))
          return false;
      }
      Q.encInfo(S);
      return true;
    };
    M["access_context::current"] = [=](Q_ &Q, ArrayRef<QArg> A, RK) {
      APValue S;
      if (!A.empty())
        return Bad(Q);
      if (!Scope(Q, S))
        return false;
      Q.encAccess(S, APValue(ReflectionValue()));
      return true;
    };
    M["access_context::unprivileged"] = [=](Q_ &Q, ArrayRef<QArg> A, RK) {
      if (!A.empty())
        return Bad(Q);
      Q.encAccess(
          APValue(ReflectionValue::makeNamespace(Q.C.getTranslationUnitDecl())),
          APValue(ReflectionValue()));
      return true;
    };
    M[".via"] = [=](Q_ &Q, ArrayRef<QArg> A, RK) {
      if (A.size() != 2 || A[0].K != 'a' || A[1].K != 'h')
        return Bad(Q);
      APValue D;
      meta::DirectArg CA[] = {Q.info(A[1].R)};
      if (!Q.callInfo(Builtin::BI__builtin_meta_check_designating_class, CA, D))
        return false;
      Q.encAccess(A[0].R, D);
      return true;
    };

    // Modules, token reflections, the preprocessor (modules.h,
    // token-reflections.h, decorators.h, preprocessor.h, annotations.h).
    unsigned TM = Builtin::BI__builtin_ti_module;
    unsigned TMQ = Builtin::BI__builtin_ti_module_query;
    unsigned TR = Builtin::BI__builtin_ti_token_reflection;
    unsigned TRQ = Builtin::BI__builtin_ti_token_reflection_query;
    unsigned PP = Builtin::BI__builtin_ti_preprocessor;
    M["current_module"] = selected(TM, {0}, RK::info);
    M["is_exported"] = selected(TMQ, {0}, RK::bool_);
    M["is_native_module"] = selected(TMQ, {1}, RK::bool_);
    M["is_open"] = selected(Builtin::BI__builtin_ti_edit_query, {0}, RK::bool_);
    M["default_argument_of"] = selected(TR, {0}, RK::tokens);
    M["default_initializer_of"] = selected(TR, {1}, RK::tokens);
    M["function_body_of"] = selected(TR, {2}, RK::info);
    M["body_tokens_of"] = selected(TR, {3}, RK::tokens);
    M["class_definition_of"] = selected(TR, {6}, RK::info);
    M["member_specification_tokens_of"] = selected(TR, {7}, RK::tokens);
    M["base_clause_tokens_of"] = selected(TR, {8}, RK::tokens);
    M["declaration_tokens_of"] = selected(TR, {9}, RK::tokens);
    M["initializer_tokens_of"] = selected(TR, {10}, RK::tokens);
    M["is_function_body"] = selected(TRQ, {0}, RK::bool_);
    M["is_class_definition"] = selected(TRQ, {1}, RK::bool_);
    M["class_key_of"] = selected(TRQ, {2}, RK::enum_);
    M["current_preprocessor_context"] = selected(PP, {0}, RK::info);
    M["macro_definitions_of"] = selected(PP, {1}, RK::info);
    M["translation_unit_of"] = selected(PP, {2}, RK::info);
    M["evaluation_place_of"] = selected(PP, {3}, RK::info);
    M["preprocess"] = selected(PP, {4}, RK::tokens);
    M["member_initializers_of"] = [=](Q_ &Q, ArrayRef<QArg> A, RK) {
      if (A.size() != 1 || A[0].K != 'h')
        return Bad(Q);
      int64_t N = 0;
      meta::DirectArg CA[] = {Q.integer(Q.C.IntTy, 3), Q.info(A[0].R)};
      if (!Q.callInt(TRQ, CA, N))
        return false;
      std::vector<std::pair<APValue, APValue>> V;
      for (int64_t I = 0; I != N; ++I) {
        APValue What, Init;
        meta::DirectArg WA[] = {Q.integer(Q.C.IntTy, 4), Q.info(A[0].R),
                                Q.integer(Q.C.LongTy, I)};
        meta::DirectArg IA[] = {Q.integer(Q.C.IntTy, 5), Q.info(A[0].R),
                                Q.integer(Q.C.LongTy, I)};
        if (!Q.callInfo(TR, WA, What) || !Q.callInfo(TR, IA, Init))
          return false;
        V.emplace_back(What, Init);
      }
      Q.Out.list(2);
      Q.Out.str("P");
      Q.Out.list(V.size());
      for (auto &[W, I] : V) {
        Q.Out.list(2);
        Q.Out.u(Q.handle(W));
        Q.Out.u(Q.handle(I));
      }
      return true;
    };
    M["preprocessor_definitions"] = [=](Q_ &Q, ArrayRef<QArg> A, RK) {
      if (A.size() != 1 || A[0].K != 'h')
        return Bad(Q);
      int64_t N = 0;
      meta::DirectArg CA[] = {Q.integer(Q.C.IntTy, 0), Q.info(A[0].R)};
      if (!Q.callInt(Builtin::BI__builtin_ti_preprocessor_query, CA, N))
        return false;
      std::vector<std::pair<std::string, std::string>> V;
      for (int64_t I = 0; I < N; ++I) {
        std::optional<std::string> Name, Repl;
        meta::DirectArg NA[] = {Q.integer(Q.C.IntTy, 0), Q.info(A[0].R),
                                Q.integer(Q.C.LongTy, I)};
        meta::DirectArg RA[] = {Q.integer(Q.C.IntTy, 1), Q.info(A[0].R),
                                Q.integer(Q.C.LongTy, I)};
        if (!Q.callText(Builtin::BI__builtin_ti_preprocessor_text, NA, Name) ||
            !Q.callText(Builtin::BI__builtin_ti_preprocessor_text, RA, Repl))
          return false;
        V.emplace_back(Name.value_or(""), Repl.value_or(""));
      }
      Q.Out.list(2);
      Q.Out.str("T");
      Q.Out.list(V.size());
      for (auto &[Na, Re] : V) {
        Q.Out.list(2);
        Q.Out.str(Na);
        Q.Out.str(Re);
      }
      return true;
    };

    // Tokens (tokens.h, token_sequence.h).
    unsigned TS = Builtin::BI__builtin_ti_token_seq;
    unsigned TQ = Builtin::BI__builtin_ti_token_query;
    unsigned TT = Builtin::BI__builtin_ti_token_text;
    M["is_entity_token"] = selected(TQ, {4}, RK::bool_);
    M["is_value_token"] = selected(TQ, {5}, RK::bool_);
    M["is_joint"] = selected(TQ, {8}, RK::bool_);
    M["token_kind_of"] = selected(TQ, {1}, RK::enum_);
    M["punctuator_of"] = selected(
        TQ, {3}, RK::enum_, [](int64_t V) { return V >= 0; },
        "token is not a punctuator");
    M["current_access"] = selected(
        TQ, {6, 0}, RK::enum_, [](int64_t V) { return V >= 0; },
        "current_access: the consteval block is not in a class body");
    M["pretty_string_of"] = selected(TT, {1}, RK::text);
    M["source_text_of"] =
        selected(TT, {4}, RK::text, nullptr,
                 "the token sequence is not one piece of source text");
    M["__native_symbol_of_punctuator"] = selected(TT, {3}, RK::text);
    M["entity_of"] = [=](Q_ &Q, ArrayRef<QArg> A, RK) {
      if (A.size() != 1 || A[0].K != 'k')
        return Bad(Q);
      int64_t E = 0;
      meta::DirectArg EA[] = {Q.integer(Q.C.IntTy, 4), Q.info(A[0].R)};
      if (!Q.callInt(TQ, EA, E))
        return false;
      if (!E) {
        Q.Error = "the token is not an entity token";
        return false;
      }
      meta::DirectArg SA[] = {Q.integer(Q.C.IntTy, 11), Q.info(A[0].R)};
      APValue R;
      if (!Q.callInfo(TS, SA, R))
        return false;
      Q.encInfo(R);
      return true;
    };
    for (auto [Name, Sev] : {std::pair<StringRef, int>{"error_at", 0},
                             {"warning_at", 1},
                             {"note_at", 2}}) {
      M[Name] = [=, Sev = Sev](Q_ &Q, ArrayRef<QArg> A, RK) {
        if (A.size() != 2 || A[1].K != 's')
          return Bad(Q);
        std::vector<APValue> Cs =
            Q_::chars(A[1].S, Q.C.CharTy, Q.C);
        APValue R;
        if (A[0].K == 'h' && Sev == 0) {
          // error_at(info, message) (native.h).
          meta::DirectArg NA[] = {Q.integer(Q.C.IntTy, 13), Q.info(A[0].R),
                                  Q.array(Q.C.CharTy, Cs),
                                  Q.integer(Q.C.getSizeType(), Cs.size())};
          if (!Q.call(Builtin::BI__builtin_ti_native, NA, R))
            return false;
        } else if (A[0].K == 'q' || A[0].K == 'k') {
          meta::DirectArg TA[] = {Q.integer(Q.C.IntTy, 14), Q.info(A[0].R),
                                  Q.integer(Q.C.IntTy, Sev),
                                  Q.array(Q.C.CharTy, Cs),
                                  Q.integer(Q.C.getSizeType(), Cs.size())};
          if (!Q.call(TS, TA, R))
            return false;
        } else {
          return Bad(Q);
        }
        Q.encVoid();
        return true;
      };
    }
    M["__native_tokens_size"] = [=](Q_ &Q, ArrayRef<QArg> A, RK) {
      int64_t N = 0;
      if (A.size() != 1 || A[0].K != 'q')
        return Bad(Q);
      if (!tokenSize(Q, A[0].R, N))
        return false;
      Q.encU(N);
      return true;
    };
    auto At = [=](Q_ &Q, const APValue &S, int64_t I) {
      int64_t N = 0;
      if (!tokenSize(Q, S, N))
        return false;
      if (I < 0 || I >= N) {
        Q.Error = "token_sequence index out of range";
        return false;
      }
      APValue R;
      if (!tokenSub(Q, S, I, 1, R))
        return false;
      Q.encInfo(R, 'k');
      return true;
    };
    M["__native_tokens_at"] = [=](Q_ &Q, ArrayRef<QArg> A, RK) {
      if (A.size() != 2 || A[0].K != 'q')
        return Bad(Q);
      return At(Q, A[0].R, (int64_t)A[1].U);
    };
    M["__native_tokens_front"] = [=](Q_ &Q, ArrayRef<QArg> A, RK) {
      if (A.size() != 1 || A[0].K != 'q')
        return Bad(Q);
      return At(Q, A[0].R, 0);
    };
    M["__native_tokens_back"] = [=](Q_ &Q, ArrayRef<QArg> A, RK) {
      int64_t N = 0;
      if (A.size() != 1 || A[0].K != 'q')
        return Bad(Q);
      if (!tokenSize(Q, A[0].R, N))
        return false;
      return At(Q, A[0].R, N - 1);
    };
    M["__native_tokens_subseq"] = [=](Q_ &Q, ArrayRef<QArg> A, RK) {
      int64_t N = 0;
      if (A.size() != 3 || A[0].K != 'q')
        return Bad(Q);
      if (!tokenSize(Q, A[0].R, N))
        return false;
      uint64_t Pos = A[1].U, Len = A[2].U;
      if (Pos > (uint64_t)N) {
        Q.Error = "token_sequence::subseq position out of range";
        return false;
      }
      if (Len != ~0ULL && Len > N - Pos) {
        Q.Error = "token_sequence::subseq range out of range";
        return false;
      }
      APValue R;
      if (!tokenSub(Q, A[0].R, Pos, Len, R))
        return false;
      Q.encInfo(R, 'q');
      return true;
    };
    auto Cat = [=](Q_ &Q, ArrayRef<QArg> A, RK) {
      if (A.size() != 2)
        return Bad(Q);
      APValue R;
      if (!tokenCat(Q, A[0].R, A[1].R, R))
        return false;
      Q.encInfo(R, 'q');
      return true;
    };
    M["__native_tokens_plus"] = Cat;
    M["__native_tokens_plus_token"] = Cat;
    M["__native_token_plus_tokens"] = Cat;
    auto Eq = [=](Q_ &Q, ArrayRef<QArg> A, RK) {
      if (A.size() != 2)
        return Bad(Q);
      Q.encU(tokenEquals(A[0].R, A[1].R));
      return true;
    };
    M["__native_tokens_eq"] = Eq;
    M["__native_tokens_eq_token"] = Eq;
    M["__native_token_eq"] = Eq;
    M["__native_access_specifier"] = [=](Q_ &Q, ArrayRef<QArg> A, RK) {
      if (A.size() != 1)
        return Bad(Q);
      // access_specifier (decorators.h): public:, protected: or private:.
      static const char *Text[] = {"public:", "protected:", "private:"};
      long long K = A[0].I;
      APValue R;
      if (!tokenize(Q, Text[K == 0 ? 0 : K == 1 ? 1 : 2], R))
        return false;
      Q.encInfo(R, 'q');
      return true;
    };
    M["__native_split_commas"] = [=](Q_ &Q, ArrayRef<QArg> A, RK) {
      // split_commas (tokens.h), on the same queries.
      if (A.empty() || A[0].K != 'q')
        return Bad(Q);
      bool Angles = A.size() > 1 && A[1].U;
      int64_t N = 0;
      if (!tokenSize(Q, A[0].R, N))
        return false;
      std::vector<APValue> Pieces;
      if (N == 0) {
        Q.Out.list(2);
        Q.Out.str("Q");
        Q.Out.list(0);
        return true;
      }
      int Depth = 0;
      SmallVector<int, 4> AngleDepths;
      int64_t Start = 0;
      auto CloseAngle = [&] {
        if (Angles && !AngleDepths.empty() && AngleDepths.back() == Depth)
          AngleDepths.pop_back();
      };
      auto Piece = [&](int64_t From, int64_t To) {
        APValue R;
        if (!tokenSub(Q, A[0].R, From, To - From, R))
          return false;
        Pieces.push_back(R);
        return true;
      };
      for (int64_t I = 0; I != N; ++I) {
        // The punctuator by its spelling (digraphs as the brackets they
        // are; [: and :] are not brackets).
        APValue T;
        int64_t P = -1;
        if (!tokenSub(Q, A[0].R, I, 1, T) || !punctuatorOf(Q, T, P))
          return false;
        if (P < 0)
          continue;
        std::optional<std::string> Sp;
        meta::DirectArg SA[] = {Q.integer(Q.C.IntTy, 0), Q.info(T)};
        if (!Q.callText(TT, SA, Sp) || !Sp)
          return false;
        StringRef U = *Sp;
        if (U == "(" || U == "[" || U == "{" || U == "<:" || U == "<%") {
          ++Depth;
        } else if (U == ")" || U == "]" || U == "}" || U == ":>" ||
                   U == "%>") {
          while (Angles && !AngleDepths.empty() && AngleDepths.back() >= Depth)
            AngleDepths.pop_back();
          if (Depth > 0)
            --Depth;
        } else if (Angles && U == "<") {
          AngleDepths.push_back(Depth);
        } else if (Angles && U == ">") {
          CloseAngle();
        } else if (Angles && U == ">>") {
          CloseAngle();
          CloseAngle();
        } else if (U == "," && Depth == 0 && AngleDepths.empty()) {
          if (!Piece(Start, I))
            return false;
          Start = I + 1;
        }
      }
      if (!Piece(Start, N))
        return false;
      Q.Out.list(2);
      Q.Out.str("Q");
      Q.Out.list(Pieces.size());
      for (const APValue &R : Pieces)
        Q.Out.u(Q.handle(R));
      return true;
    };
    auto Pieces = [=](int Op) {
      return [=](Q_ &Q, ArrayRef<QArg> A, RK) {
        // id, str_lit, tokenize (tokens.h): the pieces as they are given;
        // tokenize lexes the text between reflection pieces once, and a
        // reflection becomes the token \(r) inserts.
        ASTContext &C = Q.C;
        auto Run = [&](ArrayRef<QArg> Ps, APValue &R) {
          SmallVector<meta::DirectArg, 8> Args;
          std::vector<std::vector<APValue>> Arrays;
          Arrays.reserve(Ps.size());
          Args.push_back(Q.integer(C.IntTy, Op));
          for (const QArg &X : Ps) {
            switch (X.K) {
            case 's':
              Arrays.push_back(Q_::chars(X.S, C.CharTy, C));
              Args.push_back(Q.array(C.CharTy, Arrays.back()));
              Args.push_back(Q.integer(C.getSizeType(), X.S.size()));
              break;
            case 'i':
              Args.push_back(Q.integer(C.LongLongTy, X.U));
              break;
            case 'u':
              Args.push_back(Q.integer(C.UnsignedLongLongTy, X.U));
              break;
            case 'q':
            case 'k':
              Args.push_back(Q.info(X.R));
              break;
            default:
              return false;
            }
          }
          return Q.callInfo(TS, Args, R);
        };
        APValue R;
        if (Op != 10 || llvm::none_of(A, [](const QArg &X) { return X.K == 'h'; })) {
          if (!Run(A, R))
            return Q.Error.empty() ? Bad(Q) : false;
          Q.encInfo(R, Op == 10 ? 'q' : 'k');
          return true;
        }
        // tokenize with reflection pieces.
        APValue Acc;
        bool Have = false;
        auto Append = [&](const APValue &X) {
          if (!Have) {
            Acc = X;
            Have = true;
            return true;
          }
          return tokenCat(Q, Acc, X, Acc);
        };
        size_t Begin = 0;
        for (size_t I = 0; I <= A.size(); ++I) {
          if (I != A.size() && A[I].K != 'h')
            continue;
          if (I > Begin) {
            APValue T;
            if (!Run(A.slice(Begin, I - Begin), T) || !Append(T))
              return Q.Error.empty() ? Bad(Q) : false;
          }
          if (I != A.size()) {
            APValue T;
            meta::DirectArg RA[] = {Q.integer(C.IntTy, 5), Q.info(A[I].R)};
            if (!Q.callInfo(TS, RA, T) || !Append(T))
              return false;
          }
          Begin = I + 1;
        }
        if (!Have) {
          meta::DirectArg EA[] = {Q.integer(C.IntTy, 1)};
          if (!Q.callInfo(TS, EA, Acc))
            return false;
        }
        Q.encInfo(Acc, 'q');
        return true;
      };
    };
    M["id"] = Pieces(8);
    M["str_lit"] = Pieces(9);
    M["tokenize"] = Pieces(10);

    // Names (names.h, tokens.h).
    auto OpSymbol = [](bool U8) {
      return [U8](Q_ &Q, ArrayRef<QArg> A, RK) {
        if (A.size() != 1 || (A[0].K != 'i' && A[0].K != 'u')) {
          Q.Error = "cannot be called with these arguments";
          return false;
        }
        std::optional<StringRef> S = meta::operatorSymbol(A[0].U);
        if (!S) {
          Q.Error = "not an operator";
          return false;
        }
        (void)U8;
        Q.encText(*S);
        return true;
      };
    };
    M["__native_symbol_of_operator"] = OpSymbol(false);
    M["__native_u8symbol_of_operator"] = OpSymbol(true);
    M["symbol_of"] = M["__native_symbol_of_punctuator"];
    // __token_spelling(token) (native_query.h): token_text 5.
    M["__token_spelling"] = selected(TT, {5}, RK::text);
    // __token_bracket_step(token) (native_query.h): +1 for ( [ {, -1 for
    // ) ] }, else 0 (punctuator numbers of MetaTokens.cpp PunctuatorKinds).
    M["__token_bracket_step"] = [=](Q_ &Q, ArrayRef<QArg> A, RK) {
      if (A.size() != 1 || A[0].K != 'k')
        return Bad(Q);
      int64_t P = 0;
      meta::DirectArg PA[] = {Q.integer(Q.C.IntTy, 3), Q.info(A[0].R)};
      if (!Q.callInt(TQ, PA, P))
        return false;
      int64_t Step = P >= 0 && P <= 5 ? (P % 2 ? -1 : 1) : 0;
      Q.encI(Step);
      return true;
    };
    // identifier_of(token) (tokens.h): the spelling of an identifier token.
    {
      auto OfInfo = same(Builtin::BI__builtin_meta_identifier_of);
      M["identifier_of"] = [=](Q_ &Q, ArrayRef<QArg> A, RK K) {
        if (A.size() != 1 || A[0].K != 'k')
          return OfInfo(Q, A, K);
        int64_t Kind = 0;
        meta::DirectArg KA[] = {Q.integer(Q.C.IntTy, 1), Q.info(A[0].R)};
        if (!Q.callInt(TQ, KA, Kind))
          return false;
        if (Kind != 0) {
          Q.Error = "token is not an identifier";
          return false;
        }
        meta::DirectArg TA[] = {Q.integer(Q.C.IntTy, 2), Q.info(A[0].R)};
        std::optional<std::string> Text;
        if (!Q.callText(TT, TA, Text))
          return false;
        Q.encText(*Text);
        return true;
      };
    }
    // __token_punct_chars(token) (native_query.h): a punctuator's primary
    // spelling; empty for other tokens and for one spelled with letters.
    M["__token_punct_chars"] = [=](Q_ &Q, ArrayRef<QArg> A, RK) {
      if (A.size() != 1 || A[0].K != 'k')
        return Bad(Q);
      int64_t P = 0;
      meta::DirectArg PA[] = {Q.integer(Q.C.IntTy, 3), Q.info(A[0].R)};
      if (!Q.callInt(TQ, PA, P))
        return false;
      std::optional<std::string> Out(std::in_place);
      if (P >= 0) {
        meta::DirectArg SA[] = {Q.integer(Q.C.IntTy, 5), Q.info(A[0].R)};
        std::optional<std::string> W;
        if (!Q.callText(TT, SA, W))
          return false;
        if (!W->empty() && !isAsciiIdentifierStart((*W)[0])) {
          meta::DirectArg YA[] = {Q.integer(Q.C.IntTy, 3),
                                  Q.integer(Q.C.IntTy, P)};
          if (!Q.callText(TT, YA, Out))
            return false;
        }
      }
      Q.encText(*Out);
      return true;
    };
    M["u8symbol_of"] = OpSymbol(true);
    M["offset_of"] = [=](Q_ &Q, ArrayRef<QArg> A, RK) {
      if (A.size() != 1 || A[0].K != 'h')
        return Bad(Q);
      int64_t Bytes = 0, Bits = 0;
      meta::DirectArg OA[] = {Q.info(A[0].R)};
      if (!Q.callInt(Builtin::BI__builtin_meta_offset_of, OA, Bytes) ||
          !Q.callInt(Builtin::BI__builtin_meta_bit_offset_of, OA, Bits))
        return false;
      Q.Out.list(3);
      Q.Out.str("m");
      Q.Out.i(Bytes);
      Q.Out.i(Bits);
      return true;
    };
    M["source_location_of"] = [=](Q_ &Q, ArrayRef<QArg> A, RK) {
      if (A.size() != 1 || A[0].K != 'h')
        return Bad(Q);
      SourceLocation L;
      const DeclContext *DC = nullptr;
      meta::sourceLocationOf(A[0].R.getReflection(), L, DC);
      std::string File, Func;
      unsigned Line = 0, Col = 0;
      if (L.isValid()) {
        // As __builtin_source_location() gives it there (SourceLocExpr).
        PresumedLoc P = Q.C.getSourceManager().getPresumedLoc(
            Q.C.getSourceManager().getExpansionRange(L).getEnd());
        if (P.isValid()) {
          SmallString<256> Path(P.getFilename());
          Preprocessor::processPathForFileMacro(Path, Q.C.getLangOpts(),
                                                Q.C.getTargetInfo());
          File = Path.str().str();
          Line = P.getLine();
          Col = P.getColumn();
        }
        const auto *D = dyn_cast_if_present<Decl>(DC);
        if (D && !isa<TranslationUnitDecl>(D))
          Func = PredefinedExpr::ComputeName(PredefinedIdentKind::PrettyFunction,
                                             D);
      }
      Q.Out.list(5);
      Q.Out.str("c");
      Q.Out.str(File);
      Q.Out.u(Line);
      Q.Out.u(Col);
      Q.Out.str(Func);
      return true;
    };
    M["reflect_constant_string"] = [=](Q_ &Q, ArrayRef<QArg> A, RK) {
      if (A.size() != 1 || A[0].K != 's')
        return Bad(Q);
      // define.h: the characters as an array constant, without a
      // terminating null.
      ASTContext &C = Q.C;
      std::vector<APValue> Vals;
      // The characters and a terminating null (define.h).
      for (char Ch : A[0].S + std::string(1, 0)) {
        APValue V;
        meta::DirectArg CA[] = {Q.integer(C.CharTy, (unsigned char)Ch)};
        if (!Q.callInfo(Builtin::BI__builtin_meta_reflect_constant, CA, V))
          return false;
        Vals.push_back(V);
      }
      meta::DirectArg AA[] = {
          Q.info(APValue(ReflectionValue::makeType(C.CharTy))),
          Q.array(C.MetaInfoTy, Vals),
          Q.integer(C.getSizeType(), Vals.size())};
      APValue R;
      if (!Q.callInfo(Builtin::BI__builtin_meta_reflect_constant_array, AA, R))
        return false;
      Q.encInfo(R);
      return true;
    };

    // The services of native code (native_query.h, 4.4).
    M["lookup"] = [=](Q_ &Q, ArrayRef<QArg> A, RK) {
      if (A.size() != 2 || A[0].K != 'h' || A[1].K != 's')
        return Bad(Q);
      APValue R;
      if (!Q.N.lookup(A[0].R, A[1].S, R, Q.Error))
        return false;
      Q.encInfo(R);
      return true;
    };
    M["depends_on"] = selected(Builtin::BI__builtin_ti_native, {11}, RK::void_);
    M["error_in_file"] =
        selected(Builtin::BI__builtin_ti_native, {12}, RK::void_);
    return M;
  }();
  return M;
}

/// The kind of result of each row of native_queries.def.
const llvm::StringMap<RK> &tableKinds() {
  static const llvm::StringMap<RK> M = [] {
    llvm::StringMap<RK> M;
#define __TIN_NATIVE_QUERY(Name, Kind) M[#Name] = RK::Kind##_k;
#define info_k info
#define bool_k bool_
#define size_k size
#define text_k text
#define infos_k infos
#define access_k access
#define offset_k offset
#define location_k location
#define operator_k operator_
#define ordering_k ordering
#define void_k void_
#define tokens_k tokens
#include "../Headers/cxx/__meta/native_queries.def"
#undef __TIN_NATIVE_QUERY
    return M;
  }();
  return M;
}

/// The serialization of \p V, a value of the arithmetic or enumeration type
/// \p T, as wire<T>::to writes it (wire.h: an enumeration as its underlying
/// type; floating point as __wire_put_float does). False for other types.
bool encodeScalar(ASTContext &C, QualType T, const APValue &V,
                  std::string &Out) {
  T = T.getCanonicalType().getUnqualifiedType();
  if (const auto *ET = T->getAs<EnumType>())
    T = ET->getDecl()->getIntegerType().getCanonicalType();
  if (T->isBooleanType() || T->isUnsignedIntegerType()) {
    if (!V.isInt())
      return false;
    Out += 'u';
    put8(Out, V.getInt().getZExtValue());
    return true;
  }
  if (T->isIntegerType()) {
    if (!V.isInt())
      return false;
    Out += 'i';
    put8(Out, (unsigned long long)V.getInt().getExtValue());
    return true;
  }
  if (T->isRealFloatingType()) {
    if (!V.isFloat())
      return false;
    // In the program's long double: v = a * 2^e, 2^(d-1) <= a < 2^d.
    const llvm::fltSemantics &LD = C.getFloatTypeSemantics(C.LongDoubleTy);
    llvm::APFloat F = V.getFloat();
    bool Lost = false;
    F.convert(LD, llvm::APFloat::rmNearestTiesToEven, &Lost);
    Out += 'f';
    unsigned char Sign = F.isNegative() ? 0x80 : 0;
    if (F.isNaN()) {
      Out += char(Sign | 2);
      return true;
    }
    if (F.isInfinity()) {
      Out += char(Sign | 1);
      return true;
    }
    Out += char(Sign);
    long long E = 0;
    unsigned long long Hi = 0, Lo = 0;
    if (!F.isZero()) {
      F.clearSign();
      int D = llvm::APFloat::semanticsPrecision(LD);
      E = llvm::ilogb(F) - (D - 1);
      llvm::APFloat A = llvm::scalbn(F, -E, llvm::APFloat::rmNearestTiesToEven);
      llvm::APSInt I(128, /*isUnsigned=*/true);
      bool Exact = false;
      A.convertToInteger(I, llvm::APFloat::rmTowardZero, &Exact);
      Hi = I.extractBitsAsZExtValue(64, 64);
      Lo = I.extractBitsAsZExtValue(64, 0);
    }
    put8(Out, (unsigned long long)E);
    put8(Out, Hi);
    put8(Out, Lo);
    return true;
  }
  return false;
}

/// A value of the arithmetic or enumeration type \p T from its
/// serialization (wire<T>::from), or false.
bool decodeScalar(ASTContext &C, QualType T, const Wire &W, APValue &V) {
  QualType U = T.getCanonicalType().getUnqualifiedType();
  if (const auto *ET = U->getAs<EnumType>())
    U = ET->getDecl()->getIntegerType().getCanonicalType();
  if (!U->isIntegerType() || (W.Kind != 'i' && W.Kind != 'u'))
    return false;
  unsigned Width = C.getIntWidth(U);
  bool Unsigned = !U->isSignedIntegerType();
  llvm::APSInt I(llvm::APInt(64, W.asU()), Unsigned);
  I = I.extOrTrunc(Width);
  I.setIsUnsigned(Unsigned);
  if (U->isBooleanType())
    I = llvm::APSInt(llvm::APInt(Width, W.asU() != 0), true);
  V = APValue(I);
  return true;
}

/// The specialization of the class template std::NAME (inline namespaces
/// such as std::__cxx11 or std::__1 included) that \p T is, or null.
const ClassTemplateSpecializationDecl *stdSpecialization(QualType T,
                                                         StringRef Name) {
  const auto *S =
      dyn_cast_or_null<ClassTemplateSpecializationDecl>(T->getAsCXXRecordDecl());
  if (!S)
    return nullptr;
  const ClassTemplateDecl *TD = S->getSpecializedTemplate();
  if (!TD->getIdentifier() || TD->getName() != Name ||
      !TD->getDeclContext()->isStdNamespace())
    return nullptr;
  return S;
}

/// Whether \p T is the class std::meta::NAME.
bool isStdMetaClass(QualType T, StringRef Name) {
  const CXXRecordDecl *RD = T->getAsCXXRecordDecl();
  if (!RD || !RD->getIdentifier() || RD->getName() != Name)
    return false;
  const auto *NS = dyn_cast<NamespaceDecl>(RD->getDeclContext());
  return NS && NS->getIdentifier() && NS->getName() == "meta" &&
         NS->getParent()->isStdNamespace();
}

/// Element \p I of the array value \p V, or null past its end.
const APValue *arrayElement(const APValue &V, uint64_t I) {
  if (!V.isArray() || I >= V.getArraySize())
    return nullptr;
  return I < V.getArrayInitializedElts() ? &V.getArrayInitializedElt(I)
                                         : &V.getArrayFiller();
}

/// The value of field \p F of the class or union value \p V; null for a
/// union's inactive member.
const APValue *fieldValue(const APValue &V, const FieldDecl *F) {
  if (V.isUnion())
    return V.getUnionField() == F ? &V.getUnionValue() : nullptr;
  if (!V.isStruct() || F->getFieldIndex() >= V.getStructNumFields())
    return nullptr;
  return &V.getStructField(F->getFieldIndex());
}

/// The value of the data member of the class value \p V (of type \p T) named
/// one of \p Names: a direct member of \p T, else one in its bases, else one
/// in its members of class type (the libraries keep them in subobjects:
/// optional's _M_payload, string's _M_dataplus), depth first; its type in
/// \p FT. Null if there is none (or it is a union's inactive member).
const APValue *memberNamed(QualType T, const APValue &V,
                           ArrayRef<StringRef> Names, QualType &FT) {
  const CXXRecordDecl *RD = T->getAsCXXRecordDecl();
  if (!RD || !RD->hasDefinition())
    return nullptr;
  for (const FieldDecl *F : RD->fields())
    if (F->getIdentifier() && llvm::is_contained(Names, F->getName())) {
      FT = F->getType();
      return fieldValue(V, F);
    }
  if (V.isStruct()) {
    unsigned I = 0;
    for (const CXXBaseSpecifier &B : RD->bases()) {
      if (I >= V.getStructNumBases())
        break;
      if (const APValue *M =
              memberNamed(B.getType(), V.getStructBase(I), Names, FT))
        return M;
      ++I;
    }
  }
  for (const FieldDecl *F : RD->fields())
    if (F->getType()->getAsCXXRecordDecl())
      if (const APValue *X = fieldValue(V, F))
        if (const APValue *M = memberNamed(F->getType(), *X, Names, FT))
          return M;
  return nullptr;
}

/// Values of the formats the library defines for wire<T> (wire.h,
/// native_query.h), read from and built as the compiler's own values, in C++
/// (recon/spec/behavior.md 4.4). False with an empty Error: \p T is not such
/// a format, or its standard library lays it out in a way not read here (its
/// wire<T> is run then).
class LibraryValues {
  SemaNative::DirectQuery &Q;
  ASTContext &C;

public:
  std::string Error;

  explicit LibraryValues(SemaNative::DirectQuery &Q) : Q(Q), C(Q.C) {}

  /// wire<T>::to(V), serialized.
  bool encode(QualType T, const APValue &V, std::string &Out) {
    T = T.getCanonicalType().getUnqualifiedType();
    if (T->isArithmeticType() || T->isEnumeralType())
      return encodeScalar(C, T, V, Out);
    if (C.hasSameType(T, C.MetaInfoTy)) {
      if (!V.isReflection())
        return false;
      Out += 'u';
      put8(Out, Q.handle(V));
      return true;
    }
    if (isStdMetaClass(T, "token_sequence")) {
      const APValue *R = &V;
      if (R->isStruct() && R->getStructNumFields())
        R = &R->getStructField(0);
      if (!R->isReflection())
        return false;
      Out += 'u';
      put8(Out, Q.handle(*R));
      return true;
    }
    if (const auto *S = stdSpecialization(T, "pair")) {
      QualType FT1, FT2;
      const APValue *A = memberNamed(T, V, {"first"}, FT1);
      const APValue *B = memberNamed(T, V, {"second"}, FT2);
      if (!A || !B)
        return false;
      (void)S;
      list(Out, 2);
      return encode(FT1, *A, Out) && encode(FT2, *B, Out);
    }
    if (const auto *S = stdSpecialization(T, "array")) {
      QualType E = S->getTemplateArgs()[0].getAsType();
      uint64_t N = S->getTemplateArgs()[1].getAsIntegral().getZExtValue();
      if (N == 0) {
        list(Out, 0);
        return true;
      }
      QualType FT;
      const APValue *A =
          memberNamed(T, V, {"_M_elems", "__elems_", "_Elems"}, FT);
      if (!A)
        return false;
      list(Out, N);
      for (uint64_t I = 0; I != N; ++I) {
        const APValue *X = arrayElement(*A, I);
        if (!X || !encode(E, *X, Out))
          return false;
      }
      return true;
    }
    if (const auto *S = stdSpecialization(T, "tuple"))
      return encodeTuple(T, S, V, Out);
    if (const auto *S = stdSpecialization(T, "optional")) {
      QualType BT, VT;
      const APValue *Has =
          memberNamed(T, V, {"_M_engaged", "__engaged_", "_Has_value"}, BT);
      if (!Has || !Has->isInt())
        return false;
      if (Has->getInt() == 0) {
        list(Out, 0);
        return true;
      }
      const APValue *X =
          memberNamed(T, V, {"_M_value", "__val_", "_Value"}, VT);
      if (!X)
        return false;
      list(Out, 1);
      return encode(S->getTemplateArgs()[0].getAsType(), *X, Out);
    }
    if (const auto *S = stdSpecialization(T, "expected")) {
      QualType BT, XT;
      const APValue *Has =
          memberNamed(T, V, {"_M_has_value", "__has_val_", "_Has_value"}, BT);
      if (!Has || !Has->isInt())
        return false;
      bool Value = Has->getInt() != 0;
      const APValue *X =
          Value ? memberNamed(T, V, {"_M_val", "__val_", "_Value"}, XT)
                : memberNamed(T, V, {"_M_unex", "__unex_", "_Unexpected"}, XT);
      if (!X)
        return false;
      list(Out, 2);
      Out += 'u';
      put8(Out, Value);
      return encode(S->getTemplateArgs()[Value ? 0 : 1].getAsType(), *X, Out);
    }
    if (stdSpecialization(T, "basic_string_view") ||
        stdSpecialization(T, "basic_string")) {
      // wire.h has std::string and std::string_view: char only.
      const auto *S = stdSpecialization(T, "basic_string_view")
                          ? stdSpecialization(T, "basic_string_view")
                          : stdSpecialization(T, "basic_string");
      QualType E = S->getTemplateArgs()[0].getAsType();
      if (!C.hasSameType(E, C.CharTy))
        return false;
      bool View = stdSpecialization(T, "basic_string_view");
      QualType PT, NT;
      const APValue *P =
          View ? memberNamed(T, V, {"_M_str", "__data_", "_Mydata"}, PT)
               : memberNamed(T, V, {"_M_p"}, PT); // libstdc++
      const APValue *N =
          View ? memberNamed(T, V, {"_M_len", "__size_", "_Mysize"}, NT)
               : memberNamed(T, V, {"_M_string_length"}, NT);
      if (!P || !N || !N->isInt())
        return false;
      std::vector<APValue> Cs;
      if (!readElements(*P, E, N->getInt().getZExtValue(), Cs))
        return false;
      Out += 's';
      put8(Out, Cs.size());
      for (const APValue &Ch : Cs) {
        if (!Ch.isInt())
          return false;
        Out += char(Ch.getInt().getZExtValue() & 0xff);
      }
      return true;
    }
    if (const auto *S = stdSpecialization(T, "span")) {
      QualType E = S->getTemplateArgs()[0].getAsType();
      llvm::APSInt Ext = S->getTemplateArgs()[1].getAsIntegral();
      QualType PT, NT;
      const APValue *P = memberNamed(T, V, {"_M_ptr", "__data_", "_Mydata"}, PT);
      if (!P)
        return false;
      uint64_t N = Ext.getZExtValue();
      if (Ext.isMaxValue()) { // dynamic_extent
        const APValue *Size = memberNamed(
            T, V, {"_M_extent_value", "__size_", "_Mysize"}, NT);
        if (!Size || !Size->isInt())
          return false;
        N = Size->getInt().getZExtValue();
      }
      std::vector<APValue> Xs;
      if (!readElements(*P, E, N, Xs))
        return false;
      list(Out, Xs.size());
      for (const APValue &X : Xs)
        if (!encode(E, X, Out))
          return false;
      return true;
    }
    return false;
  }

  /// wire<T>::from(W), for a T a constant of which can be reflected
  /// (reflect_constant): arithmetic and enumeration types, info, std::pair
  /// and std::array of those.
  bool decode(QualType T, const Wire &W, APValue &V) {
    T = T.getCanonicalType().getUnqualifiedType();
    if (T->isIntegralOrEnumerationType())
      return decodeScalar(C, T, W, V);
    if (C.hasSameType(T, C.MetaInfoTy)) {
      if (W.Kind != 'u' && W.Kind != 'i')
        return false;
      if (!Q.N.reflectionFor(W.asU(), V)) {
        Error = "a std::meta::native::info used after the native call that "
                "obtained it ended";
        return false;
      }
      return true;
    }
    if (const auto *S = stdSpecialization(T, "pair")) {
      if (W.Kind != 'l' || W.L.size() != 2)
        return false;
      APValue A, B;
      if (!decode(S->getTemplateArgs()[0].getAsType(), W.L[0], A) ||
          !decode(S->getTemplateArgs()[1].getAsType(), W.L[1], B))
        return false;
      return buildRecord(T, V, [&](const FieldDecl *F, APValue &X) {
        if (!F->getIdentifier())
          return false;
        if (F->getName() == "first")
          X = A;
        else if (F->getName() == "second")
          X = B;
        else
          return false;
        return true;
      });
    }
    if (const auto *S = stdSpecialization(T, "array")) {
      QualType E = S->getTemplateArgs()[0].getAsType();
      uint64_t N = S->getTemplateArgs()[1].getAsIntegral().getZExtValue();
      if (N == 0 || W.Kind != 'l' || W.L.size() != N)
        return false;
      APValue Elems(APValue::UninitArray(), N, N);
      for (uint64_t I = 0; I != N; ++I)
        if (!decode(E, W.L[I], Elems.getArrayInitializedElt(I)))
          return false;
      return buildRecord(T, V, [&](const FieldDecl *F, APValue &X) {
        if (!F->getType()->isConstantArrayType())
          return false;
        X = Elems;
        return true;
      });
    }
    return false;
  }

private:
  static void list(std::string &Out, uint64_t N) {
    Out += 'l';
    put8(Out, N);
  }

  /// A class value of type \p T whose data members (in \p T and its bases)
  /// are given by \p Field; false if \p Field gives none for one of them.
  bool buildRecord(QualType T, APValue &V,
                   llvm::function_ref<bool(const FieldDecl *, APValue &)> Field) {
    const CXXRecordDecl *RD = T->getAsCXXRecordDecl();
    if (!RD || !RD->hasDefinition() || RD->isUnion())
      return false;
    unsigned NF = std::distance(RD->field_begin(), RD->field_end());
    V = APValue(APValue::UninitStruct(), RD->getNumBases(), NF);
    unsigned I = 0;
    for (const CXXBaseSpecifier &B : RD->bases())
      if (!buildRecord(B.getType(), V.getStructBase(I++), Field))
        return false;
    for (const FieldDecl *F : RD->fields())
      if (!Field(F, V.getStructField(F->getFieldIndex())))
        return false;
    return true;
  }

  /// std::tuple: libstdc++ (_Head_base<I, T> leaves), libc++ (__tuple_leaf<I,
  /// T> leaves) and the MSVC STL (tuple<T, Rest...> : tuple<Rest...> with
  /// _Myfirst._Val).
  bool encodeTuple(QualType T, const ClassTemplateSpecializationDecl *S,
                   const APValue &V, std::string &Out) {
    ArrayRef<TemplateArgument> Types = S->getTemplateArgs()[0].pack_elements();
    std::vector<const APValue *> Elems(Types.size());
    collectTupleLeaves(T, V, Elems, 0);
    list(Out, Types.size());
    for (size_t I = 0; I != Types.size(); ++I)
      if (!Elems[I] || !encode(Types[I].getAsType(), *Elems[I], Out))
        return false;
    return true;
  }
  void collectTupleLeaves(QualType T, const APValue &V,
                          std::vector<const APValue *> &Elems, size_t Depth) {
    const CXXRecordDecl *RD = T->getAsCXXRecordDecl();
    if (!RD || !V.isStruct())
      return;
    if (const auto *Leaf = dyn_cast<ClassTemplateSpecializationDecl>(RD)) {
      StringRef Name = Leaf->getSpecializedTemplate()->getName();
      if ((Name == "_Head_base" || Name == "__tuple_leaf") &&
          Leaf->getTemplateArgs().size() >= 2 &&
          Leaf->getTemplateArgs()[0].getKind() == TemplateArgument::Integral) {
        uint64_t I = Leaf->getTemplateArgs()[0].getAsIntegral().getZExtValue();
        if (I < Elems.size())
          Elems[I] = V.getStructNumFields() ? &V.getStructField(0)
                     : V.getStructNumBases() ? &V.getStructBase(0)
                                             : &V;
        return;
      }
    }
    // The MSVC STL: this level's element, then the rest in the base.
    QualType FT;
    if (stdSpecialization(T, "tuple") && Depth < Elems.size())
      for (const FieldDecl *F : RD->fields())
        if (F->getIdentifier() && F->getName() == "_Myfirst") {
          if (const APValue *X = memberNamed(F->getType(),
                                             V.getStructField(F->getFieldIndex()),
                                             {"_Val"}, FT))
            Elems[Depth] = X;
          Depth++;
        }
    unsigned I = 0;
    for (const CXXBaseSpecifier &B : RD->bases())
      if (I < V.getStructNumBases())
        collectTupleLeaves(B.getType(), V.getStructBase(I++), Elems, Depth);
  }

  /// The \p N values of type \p Elt from where the pointer \p P points: into
  /// a string literal, the value of a constant variable, or a lifetime-
  /// extended temporary.
  bool readElements(const APValue &P, QualType Elt, uint64_t N,
                    std::vector<APValue> &Out) {
    if (N == 0)
      return true;
    if (!P.isLValue() || P.isNullPointer() || !P.hasLValuePath() ||
        P.isLValueOnePastTheEnd())
      return false;
    APValue::LValueBase B = P.getLValueBase();
    ArrayRef<APValue::LValuePathEntry> Path = P.getLValuePath();
    const APValue *Cur = nullptr;
    QualType CT;
    if (const Expr *E = B.dyn_cast<const Expr *>()) {
      if (const auto *SL = dyn_cast<StringLiteral>(E)) {
        if (Path.size() != 1 || !Elt->isIntegerType())
          return false;
        uint64_t I0 = Path[0].getAsArrayIndex();
        unsigned W = C.getIntWidth(Elt);
        bool Unsigned = !Elt->isSignedIntegerType();
        for (uint64_t I = 0; I != N; ++I) {
          uint64_t K = I0 + I;
          if (K > SL->getLength())
            return false;
          uint32_t CU = K < SL->getLength() ? SL->getCodeUnit(K) : 0;
          Out.push_back(APValue(llvm::APSInt(llvm::APInt(W, CU), Unsigned)));
        }
        return true;
      }
      if (const auto *MTE = dyn_cast<MaterializeTemporaryExpr>(E)) {
        Cur = MTE->getOrCreateValue(false);
        CT = MTE->getType();
      }
    } else if (const ValueDecl *D = B.dyn_cast<const ValueDecl *>()) {
      if (const auto *VD = dyn_cast<VarDecl>(D)) {
        Cur = VD->getEvaluatedValue();
        if (!Cur)
          Cur = VD->evaluateValue();
        CT = VD->getType();
      }
    }
    if (!Cur)
      return false;
    for (size_t K = 0; K != Path.size(); ++K) {
      if (const ArrayType *AT = C.getAsArrayType(CT)) {
        uint64_t Idx = Path[K].getAsArrayIndex();
        if (K + 1 == Path.size()) {
          for (uint64_t I = 0; I != N; ++I) {
            const APValue *X = arrayElement(*Cur, Idx + I);
            if (!X)
              return false;
            Out.push_back(*X);
          }
          return true;
        }
        Cur = arrayElement(*Cur, Idx);
        if (!Cur)
          return false;
        CT = AT->getElementType();
        continue;
      }
      const CXXRecordDecl *RD = CT->getAsCXXRecordDecl();
      if (!RD)
        return false;
      const Decl *M = Path[K].getAsBaseOrMember().getPointer();
      if (const auto *F = dyn_cast<FieldDecl>(M)) {
        if (Cur->isUnion()) {
          if (Cur->getUnionField() != F)
            return false;
          Cur = &Cur->getUnionValue();
        } else {
          if (!Cur->isStruct() || F->getFieldIndex() >= Cur->getStructNumFields())
            return false;
          Cur = &Cur->getStructField(F->getFieldIndex());
        }
        CT = F->getType();
        continue;
      }
      const auto *BD = cast<CXXRecordDecl>(M)->getCanonicalDecl();
      unsigned I = 0;
      bool Found = false;
      for (const CXXBaseSpecifier &Base : RD->bases()) {
        if (Base.getType()->getAsCXXRecordDecl()->getCanonicalDecl() == BD) {
          Found = true;
          CT = Base.getType();
          break;
        }
        ++I;
      }
      if (!Found || !Cur->isStruct() || I >= Cur->getStructNumBases())
        return false;
      Cur = &Cur->getStructBase(I);
    }
    // A pointer to a single object.
    if (N != 1)
      return false;
    Out.push_back(*Cur);
    return true;
  }
};

/// gtl::literal_value's conversion of the literal's value \p UV (of type
/// \p U) to \p T (native_query.h __literal_as): false with \p Err if it does
/// not fit.
bool convertLiteral(ASTContext &C, QualType T, const APValue &UV, APValue &TV,
                    std::string &Err) {
  T = T.getCanonicalType().getUnqualifiedType();
  if (T->isRealFloatingType()) {
    const llvm::fltSemantics &TS = C.getFloatTypeSemantics(T);
    bool Lost = false;
    if (UV.isFloat()) {
      llvm::APFloat F = UV.getFloat();
      if (F.isFinite()) {
        // A value out of the range of T does not fit; rounding does.
        llvm::APFloat Max = llvm::APFloat::getLargest(TS);
        Max.convert(F.getSemantics(), llvm::APFloat::rmNearestTiesToEven,
                    &Lost);
        llvm::APFloat A = F;
        A.clearSign();
        if (A.compare(Max) == llvm::APFloat::cmpGreaterThan) {
          Err = "literal_value: the value does not fit the type";
          return false;
        }
      }
      F.convert(TS, llvm::APFloat::rmNearestTiesToEven, &Lost);
      TV = APValue(F);
      return true;
    }
    llvm::APFloat F(TS);
    F.convertFromAPInt(UV.getInt(), UV.getInt().isSigned(),
                       llvm::APFloat::rmNearestTiesToEven);
    TV = APValue(F);
    return true;
  }
  if (UV.isFloat()) {
    Err = "literal_value: a floating value does not fit an integral type";
    return false;
  }
  const llvm::APSInt &V = UV.getInt();
  unsigned W = C.getIntWidth(T);
  bool Unsigned = !T->isSignedIntegerType();
  llvm::APSInt R = V.extOrTrunc(W);
  R.setIsUnsigned(Unsigned);
  if (!llvm::APSInt::isSameValue(R, V) ||
      (T->isBooleanType() && V != 0 && V != 1)) {
    Err = "literal_value: the value does not fit the type";
    return false;
  }
  TV = APValue(R);
  return true;
}

} // namespace

/// extract<T>(r), reflect_constant(v), reflect_constant_array(r) and
/// gtl::literal_value<T>(t) for the formats the library defines (4.2): the
/// value read or built here, in C++ (4.4). False (and nothing written) for
/// another T: a wire<T> the user wrote (or one not read here) is run.
bool SemaNative::answerLibraryValue(StringRef In, std::string &Out) {
  Wire Q;
  const char *P = In.data();
  if (!parseWire(P, In.data() + In.size(), Q) || Q.Kind != 'l' ||
      Q.L.size() != 3 || Q.L[0].Kind != 's')
    return false;
  StringRef Name = Q.L[0].S;
  const Wire &TA = Q.L[1], &VA = Q.L[2];
  if (TA.Kind != 'l' || TA.L.size() != 2 || TA.L[0].S != "s" ||
      VA.Kind != 'l' || VA.L.size() < 2 || !S.ParseTypeFromStringCallback)
    return false;
  DiagnosticsEngine &D = S.getDiagnostics();
  bool Suppressed = D.getSuppressAllDiagnostics();
  D.setSuppressAllDiagnostics(true);
  TypeResult TR = S.ParseTypeFromStringCallback(TA.L[1].S, "<native type>",
                                                SourceLocation());
  D.setSuppressAllDiagnostics(Suppressed);
  QualType T;
  if (!TR.isInvalid() && TR.get())
    T = Sema::GetTypeFromParser(TR.get());
  if (T.isNull())
    return false;
  ASTContext &C = S.Context;
  // native::info and native::token_sequence are, on this side, the program's
  // info and token_sequence (4.4).
  if (const CXXRecordDecl *RD = T->getAsCXXRecordDecl()) {
    const auto *NS = dyn_cast<NamespaceDecl>(RD->getDeclContext());
    if (RD->getIdentifier() && NS && NS->getIdentifier() &&
        NS->getName() == "native") {
      if (RD->getName() == "info")
        T = C.MetaInfoTy;
      else if (RD->getName() == "token_sequence")
        if (CXXRecordDecl *TS =
                metaClass(S, S.TokenInjection().literalMetaNamespace(),
                          "token_sequence", Frames.back().Loc))
          T = C.getCanonicalTagType(TS);
    }
  }
  DirectQuery DQ(S, *this, Frames.back().Loc, Frames.back().Source);
  LibraryValues LV(DQ);
  std::string Shown =
      Name == "__token_literal_value"
          ? ("gtl::literal_value<" + TA.L[1].S + ">")
          : ("std::meta::native::" + Name + "<" + TA.L[1].S + ">").str();
  auto Answer = [&](StringRef Enc) {
    Out = "l";
    put8(Out, 2);
    Out += 'i';
    put8(Out, 0);
    Out += Enc;
    return true;
  };
  auto Fail = [&](StringRef Msg) {
    Out = failure(Shown + ": " + Msg.str());
    return true;
  };
  auto Stale = [&] {
    Out = failure("std::meta::native: a std::meta::native::info used after "
                  "the native call that obtained it ended");
    return true;
  };
  auto Reflect = [&](QualType ET, const APValue &V, APValue &R) {
    meta::DirectArg Args[] = {{DQ.placeholder(ET), V, nullptr}};
    return meta::evaluateDirect(C, DQ.Proxy,
                                Builtin::BI__builtin_meta_reflect_constant,
                                C.MetaInfoTy, DQ.Loc, Args, R, DQ.Error);
  };
  auto Extract = [&](QualType ET, const APValue &R, APValue &V) {
    // __builtin_meta_extract(static_cast<T (*)()>(nullptr), r).
    QualType FnPtr = C.getPointerType(
        C.getFunctionType(ET, {}, FunctionProtoType::ExtProtoInfo()));
    meta::DirectArg Args[] = {
        {DQ.placeholder(FnPtr),
         APValue(APValue::LValueBase(), CharUnits::Zero(),
                 APValue::NoLValuePath(), /*IsNullPtr=*/true),
         nullptr},
        DQ.info(R)};
    return meta::evaluateDirect(C, DQ.Proxy, Builtin::BI__builtin_meta_extract,
                                ET, DQ.Loc, Args, V, DQ.Error);
  };

  if (Name == "extract") {
    APValue R;
    if (VA.L[0].S != "h" || !reflectionFor(VA.L[1].asU(), R))
      return Stale();
    APValue V;
    if (!Extract(T, R, V))
      return Fail(DQ.Error);
    std::string Enc;
    if (LV.encode(T, V, Enc))
      return Answer(Enc);
    return LV.Error.empty() ? false : Fail(LV.Error);
  }

  // reflect_constant and reflect_constant_array send the value as
  // wire<T>::to serialized it, in a string.
  Wire Value;
  if (Name == "reflect_constant" || Name == "reflect_constant_array") {
    const char *VP = VA.L.back().S.data();
    if (VA.L[0].S != "s" ||
        !parseWire(VP, VP + VA.L.back().S.size(), Value))
      return false;
  }

  if (Name == "reflect_constant") {
    APValue V, R;
    if (!LV.decode(T, Value, V))
      return LV.Error.empty() ? false : Fail(LV.Error);
    if (!Reflect(T, V, R))
      return Fail(DQ.Error);
    DQ.Proxy.commitEffects();
    DQ.encInfo(R);
    return Answer(DQ.Out.S);
  }

  if (Name == "reflect_constant_array") {
    // T is std::vector<E> (native_query.h); the elements as constants.
    const auto *Vec = stdSpecialization(T.getCanonicalType(), "vector");
    const Wire &W = Value;
    if (!Vec || W.Kind != 'l')
      return false;
    QualType E = Vec->getTemplateArgs()[0].getAsType();
    std::vector<APValue> Infos;
    for (const Wire &X : W.L) {
      APValue V, R;
      if (!LV.decode(E, X, V))
        return LV.Error.empty() ? false : Fail(LV.Error);
      if (!Reflect(E, V, R))
        return Fail(DQ.Error);
      Infos.push_back(R);
    }
    meta::DirectArg AA[] = {
        DQ.info(APValue(ReflectionValue::makeType(E))),
        DQ.array(C.MetaInfoTy, Infos),
        DQ.integer(C.getSizeType(), Infos.size())};
    APValue R;
    if (!DQ.callInfo(Builtin::BI__builtin_meta_reflect_constant_array, AA, R))
      return Fail(DQ.Error);
    DQ.Proxy.commitEffects();
    DQ.encInfo(R);
    return Answer(DQ.Out.S);
  }

  if (Name == "__token_literal_value") {
    APValue Tok;
    if (VA.L[0].S != "k" || !reflectionFor(VA.L[1].asU(), Tok))
      return Stale();
    QualType CT = T.getCanonicalType().getUnqualifiedType();
    if (const auto *Str = stdSpecialization(CT, "basic_string")) {
      if (!C.hasSameType(Str->getTemplateArgs()[0].getAsType(), C.CharTy))
        return false;
      int64_t N = 0;
      meta::DirectArg NA[] = {DQ.integer(C.IntTy, 7), DQ.info(Tok)};
      if (!DQ.callInt(Builtin::BI__builtin_ti_token_query, NA, N))
        return Fail(DQ.Error);
      if (N < 0)
        return Fail("literal_value: the token is not an ordinary or UTF-8 "
                    "string literal");
      std::optional<std::string> Text;
      meta::DirectArg XA[] = {DQ.integer(C.IntTy, 6), DQ.info(Tok)};
      if (!DQ.callText(Builtin::BI__builtin_ti_token_text, XA, Text))
        return Fail(DQ.Error);
      std::string Enc = "s";
      put8(Enc, N);
      Enc += Text->substr(0, N);
      return Answer(Enc);
    }
    if (!CT->isArithmeticType())
      return false;
    // The literal's value as a reflection (token_seq 13), its type, then
    // the value converted to T.
    APValue Val, Ty, UV, TV;
    meta::DirectArg VA2[] = {DQ.integer(C.IntTy, 13), DQ.info(Tok)};
    if (!DQ.callInfo(Builtin::BI__builtin_ti_token_seq, VA2, Val))
      return Fail(DQ.Error);
    meta::DirectArg TA2[] = {DQ.info(Val)};
    if (!DQ.callInfo(Builtin::BI__builtin_meta_type_of, TA2, Ty))
      return Fail(DQ.Error);
    ReflectionValue RT = Ty.getReflection();
    if (!RT.isType() || !RT.castAsType()->isArithmeticType())
      return Fail("literal_value: the literal's type is not an arithmetic "
                  "type");
    QualType U = RT.castAsType();
    if (!Extract(U, Val, UV))
      return Fail(DQ.Error);
    std::string Err, Enc;
    if (!convertLiteral(C, CT, UV, TV, Err))
      return Fail(Err);
    if (!encodeScalar(C, CT, TV, Enc))
      return false;
    return Answer(Enc);
  }
  return false;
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
  StringRef Name = Q.L[0].S;
  // extract<T>, reflect_constant(v), reflect_constant_array, literal_value:
  // values of the program's types, read and written by wire<T> (GAP: the
  // direct encoding of those values; recon/spec/behavior.md 4.4).
  if (Name == "extract" || Name == "reflect_constant" ||
      Name == "reflect_constant_array" || Name == "__token_literal_value") {
    if (answerLibraryValue(In, Out))
      return 0;
    // Other types: their wire<T> (the user's own code, or a library format
    // not encoded here yet) is run (4.4).
    return answerByEvaluation(In, Out);
  }

  // The arguments.
  SmallVector<QArg, 4> Args;
  const char *Stale = "std::meta::native: a std::meta::native::info used "
                      "after the native call that obtained it ended";
  auto Reflection = [&](const Wire &W, APValue &R) {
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
  for (size_t I = 1; I != Q.L.size(); ++I) {
    const Wire &A = Q.L[I];
    if (A.Kind != 'l' || A.L.empty() || A.L[0].Kind != 's') {
      Out = failure("std::meta::native: malformed query");
      return 0;
    }
    QArg X;
    StringRef K = A.L[0].S;
    X.K = K.empty() ? 0 : K[0];
    bool Ok = K.size() == 1;
    switch (X.K) {
    case 'h':
    case 'q':
    case 'k':
      Ok = Ok && A.L.size() == 2;
      if (Ok && X.K != 'h' && A.L[1].asU() == 0) {
        // The null handle: an empty token_sequence, and the token past its
        // end (native_query.h __native_tokens_of, __native_token_of).
        X.R = APValue(ReflectionValue::makeTokenSequence(
            TokenSequence::createEmpty(S.Context)));
        break;
      }
      if (Ok && !Reflection(A.L[1], X.R)) {
        Out = failure(X.K == 'h'
                          ? Stale
                          : "std::meta::native: a std::meta::native::" +
                                std::string(X.K == 'q' ? "token_sequence"
                                                       : "token") +
                                " used after the native call that obtained "
                                "it ended");
        return 0;
      }
      break;
    case 'a':
      Ok = Ok && A.L.size() == 3;
      if (Ok && (!Reflection(A.L[1], X.R) || !Reflection(A.L[2], X.R2))) {
        Out = failure(Stale);
        return 0;
      }
      break;
    case 's':
      Ok = Ok && A.L.size() == 2 && A.L[1].Kind == 's';
      if (Ok)
        X.S = A.L[1].S;
      break;
    case 'i':
    case 'u':
      Ok = Ok && A.L.size() == 2;
      if (Ok) {
        X.I = A.L[1].asI();
        X.U = A.L[1].asU();
      }
      break;
    case 'l':
      Ok = Ok && A.L.size() == 2 && A.L[1].Kind == 'l';
      if (Ok)
        for (const Wire &E : A.L[1].L) {
          APValue R;
          if (!Reflection(E, R)) {
            Out = failure(Stale);
            return 0;
          }
          X.List.push_back(std::move(R));
        }
      break;
    default:
      Ok = false;
    }
    if (!Ok) {
      Out = failure("std::meta::native: malformed query");
      return 0;
    }
    Args.push_back(std::move(X));
  }

  // The binding.
  std::string Shown = Name.starts_with(".")
                          ? ("std::meta::access_context::" + Name.drop_front()).str()
                          : ("std::meta::" + Name).str();
  RK Kind = RK::void_;
  Binding B;
  const llvm::StringMap<RK> &Kinds = tableKinds();
  if (auto It = Kinds.find(Name); It != Kinds.end())
    Kind = It->second;
  const llvm::StringMap<Binding> &Custom = customBindings();
  if (auto It = Custom.find(Name); It != Custom.end()) {
    B = It->second;
  } else if (unsigned ID =
                 builtinID(S.Context, ("__builtin_meta_" + Name).str())) {
    B = same(ID);
  } else if (std::optional<unsigned> K = meta::typeTraitKind(Name)) {
    B = traitRow(*K);
  } else if (std::optional<unsigned> K = meta::typeTransformKind(Name)) {
    B = transformRow(*K);
  } else {
    Out = failure(Shown + ": not available in native code");
    return 0;
  }

  DirectQuery DQ(S, *this, Frames.back().Loc, Frames.back().Source);
  if (!B(DQ, Args, Kind)) {
    Out = failure(DQ.Error.empty() ? Shown + " failed"
                                   : Shown + ": " + DQ.Error);
    return 0;
  }
  DQ.Proxy.commitEffects();
  Out = "l";
  put8(Out, 2);
  Out += 'i';
  put8(Out, 0);
  Out += DQ.Out.S;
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
