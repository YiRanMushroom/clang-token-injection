//===--- MetaNative.cpp - Token injection: native metafunctions -----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Evaluation of __builtin_ti_native and __builtin_ti_native_query
// (clang/include/clang/Basic/BuiltinsTokenInjection.td documents the
// operations), the builtins behind std::meta::native_call and
// std::meta::require_native_library (clang/lib/Headers/cxx/__meta/tokens.h),
// with the behaviour of the GCC implementation (its X4): the checks, the
// texts of the errors, one call of the native function per evaluation, none
// in a speculative evaluation. Loading libraries and calling into them is
// Sema's (TokenInjectionSema::nativeCall, clang/lib/Sema/
// NativeMacroLibraries.cpp); calls are checked by
// clang/lib/Sema/SemaMetaTokens.cpp.
//
//===----------------------------------------------------------------------===//

#include "MetaEval.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/MetaSema.h"
#include "clang/AST/TokenInjectionDump.h"
#include "clang/AST/TokenInjectionSema.h"
#include "clang/AST/TokenSequence.h"
#include "clang/AST/TokenSequenceLexing.h"
#include "clang/AST/Type.h"
#include "clang/Basic/Builtins.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Lex/Token.h"
#include "llvm/Support/raw_ostream.h"

using namespace clang;
using namespace clang::meta;

//===----------------------------------------------------------------------===//
// The interface of a native function
//===----------------------------------------------------------------------===//

/// \p DC without linkage specifications and inline namespaces around it.
static const DeclContext *enclosing(const DeclContext *DC) {
  while (true) {
    DC = DC->getRedeclContext();
    const auto *NS = dyn_cast<NamespaceDecl>(DC);
    if (!NS || !NS->isInline())
      return DC;
    DC = NS->getParent();
  }
}

static bool isNamespaceNamed(const DeclContext *DC, StringRef Name,
                             bool InGlobal) {
  const auto *NS = dyn_cast<NamespaceDecl>(enclosing(DC));
  return NS && NS->getIdentifier() && NS->getName() == Name &&
         (!InGlobal || enclosing(NS->getParent())->isTranslationUnit());
}

/// A class \p Name at namespace scope: global, or std::meta when \p StdMeta.
static bool isClassNamed(QualType T, StringRef Name, bool StdMeta) {
  const auto *RD = T->getAsRecordDecl();
  if (!RD || !RD->getIdentifier() || RD->getName() != Name)
    return false;
  const DeclContext *DC = enclosing(RD->getDeclContext());
  if (!StdMeta)
    return DC->isTranslationUnit();
  return isNamespaceNamed(DC, "meta", /*InGlobal=*/false) &&
         isNamespaceNamed(cast<NamespaceDecl>(DC)->getParent(), "std",
                          /*InGlobal=*/true);
}

static bool isU32(const ASTContext &Ctx, QualType T) {
  return T->isUnsignedIntegerType() && !T->isBooleanType() &&
         !T->isEnumeralType() && Ctx.getTypeSize(T) == 32;
}

NativeInterface clang::getNativeInterface(const FunctionDecl *FD) {
  const ASTContext &Ctx = FD->getASTContext();
  // A non-member function or a static member function (GCC: a function
  // type, not a method type).
  if (const auto *MD = dyn_cast<CXXMethodDecl>(FD); MD && !MD->isStatic())
    return NativeInterface::None;
  const auto *FPT = FD->getType()->getAs<FunctionProtoType>();
  if (!FPT || FPT->isVariadic())
    return NativeInterface::None;
  QualType Ret = FPT->getReturnType();
  if (!isClassNamed(Ret, "native_result", /*StdMeta=*/true) &&
      !isClassNamed(Ret, "tin_result", /*StdMeta=*/false))
    return NativeInterface::None;
  ArrayRef<QualType> P = FPT->getParamTypes();
  if (P.size() == 1 &&
      Ctx.hasSameType(P[0], Ctx.getPointerType(Ctx.CharTy.withConst())))
    return NativeInterface::Text;
  if (P.size() == 3 && P[0]->isPointerType() &&
      P[0]->getPointeeType().isConstQualified() &&
      isClassNamed(P[0]->getPointeeType(), "tin_api", /*StdMeta=*/false) &&
      isU32(Ctx, P[1]) && P[2]->isPointerType() &&
      !P[2]->getPointeeType().isConstQualified() &&
      isU32(Ctx, P[2]->getPointeeType()))
    return NativeInterface::Structured;
  return NativeInterface::None;
}

/// The function \p R reflects, or null.
static const FunctionDecl *getFunction(ReflectionValue R) {
  if (!R.isDeclaration())
    return nullptr;
  return dyn_cast<FunctionDecl>(R.castAsDeclaration());
}

/// \p FD as GCC's diagnostics print a declaration: 'int f1(const char *)'.
static std::string declarationText(const FunctionDecl *FD) {
  const ASTContext &C = FD->getASTContext();
  PrintingPolicy Policy = C.getPrintingPolicy();
  std::string S;
  llvm::raw_string_ostream OS(S);
  OS << FD->getReturnType().getAsString(Policy) << ' ';
  FD->printQualifiedName(OS, Policy);
  OS << '(';
  for (unsigned I = 0, N = FD->getNumParams(); I != N; ++I)
    OS << (I ? ", " : "")
       << FD->getParamDecl(I)->getType().getAsString(Policy);
  if (const auto *FPT = FD->getType()->getAs<FunctionProtoType>();
      FPT && FPT->isVariadic())
    OS << (FD->getNumParams() ? ", ..." : "...");
  OS << ')';
  return S;
}

//===----------------------------------------------------------------------===//
// native_call and require_native_library
//===----------------------------------------------------------------------===//

//===----------------------------------------------------------------------===//
// The reflection questions of a structured call (NAT-REFL)
//===----------------------------------------------------------------------===//

namespace {
/// Answers them with the metafunction builtins, run within the evaluation of
/// native_call (MetaContext::runQuery). The texts of the failures are the
/// GCC implementation's.
class MetaNativeQueries final : public NativeReflectionQueries {
  MetaContext &Ctx;

  /// Evaluates the builtin \p BuiltinID of std::meta on \p R.
  bool run(unsigned BuiltinID, QualType ResultType, ReflectionValue R,
           APValue &Result) {
    ASTContext &C = Ctx.getASTContext();
    auto *E = new (C) OpaqueValueExpr(Ctx.getCall()->getExprLoc(),
                                      C.MetaInfoTy, VK_PRValue);
    MetaArg Arg(E, APValue(R));
    return Ctx.runQuery(BuiltinID, ResultType, [&](MetaContext &Q) {
      return meta::evaluate(BuiltinID, Q, Arg, Result);
    });
  }

  bool predicate(unsigned BuiltinID, ReflectionValue R, bool &B) {
    APValue V;
    if (!run(BuiltinID, Ctx.getASTContext().BoolTy, R, V) || !V.isInt())
      return false;
    B = V.getInt().getBoolValue();
    return true;
  }

  bool reflection(unsigned BuiltinID, ReflectionValue R,
                  ReflectionValue &Out) {
    APValue V;
    if (!run(BuiltinID, Ctx.getASTContext().MetaInfoTy, R, V) ||
        !V.isReflection())
      return false;
    Out = V.getReflection();
    return true;
  }

  /// The text of a string the builtin made (MetaContext::makeStaticString).
  bool string(unsigned BuiltinID, ReflectionValue R, std::string &Out) {
    ASTContext &C = Ctx.getASTContext();
    APValue V;
    if (!run(BuiltinID, C.getPointerType(C.CharTy.withConst()), R, V) ||
        !V.isLValue())
      return false;
    const auto *SL = dyn_cast_if_present<StringLiteral>(
        V.getLValueBase().dyn_cast<const Expr *>());
    if (!SL)
      return false;
    Out = SL->getString().str();
    return true;
  }

public:
  explicit MetaNativeQueries(MetaContext &Ctx) : Ctx(Ctx) {}

  NativeQueryResult query(NativeQuery Q, ReflectionValue R) override {
    NativeQueryResult Out;
    auto Fail = [&](StringRef Why) {
      Out.Error = Why.str();
      return Out;
    };
    unsigned Pred = 0;
    switch (Q) {
    case NativeQuery::HasIdentifier:
      Pred = Builtin::BI__builtin_meta_has_identifier;
      break;
    case NativeQuery::IsType:
      Pred = Builtin::BI__builtin_meta_is_type;
      break;
    case NativeQuery::IsClassType: {
      // As the GCC implementation: a type whose type without aliases is a
      // non-union class.
      if (!predicate(Builtin::BI__builtin_meta_is_type, R, Out.Bool))
        return Fail("is_class_type failed");
      if (Out.Bool) {
        QualType T = R.castAsType().getCanonicalType();
        Out.Bool = T->isRecordType() && !T->isUnionType();
      }
      Out.Ok = true;
      return Out;
    }
    case NativeQuery::IsNamespace:
      Pred = Builtin::BI__builtin_meta_is_namespace;
      break;
    case NativeQuery::IsFunction:
      Pred = Builtin::BI__builtin_meta_is_function;
      break;
    case NativeQuery::IsVariable:
      Pred = Builtin::BI__builtin_meta_is_variable;
      break;
    case NativeQuery::IsNonstaticDataMember:
      Pred = Builtin::BI__builtin_meta_is_nonstatic_data_member;
      break;
    case NativeQuery::IsClassMember:
      Pred = Builtin::BI__builtin_meta_is_class_member;
      break;
    case NativeQuery::TypeOf:
      if (!reflection(Builtin::BI__builtin_meta_type_of, R, Out.Info))
        return Fail("reflection does not have a type");
      Out.Ok = true;
      return Out;
    case NativeQuery::ParentOf: {
      bool Has = false;
      if (!predicate(Builtin::BI__builtin_meta_has_parent, R, Has) || !Has)
        return Fail("reflection does not represent an entity with parent");
      if (!reflection(Builtin::BI__builtin_meta_parent_of, R, Out.Info))
        return Fail("parent_of failed");
      Out.Ok = true;
      return Out;
    }
    case NativeQuery::Dealias:
      if (!reflection(Builtin::BI__builtin_meta_dealias, R, Out.Info))
        return Fail("dealias failed");
      Out.Ok = true;
      return Out;
    case NativeQuery::IdentifierOf: {
      bool Has = false;
      if (!predicate(Builtin::BI__builtin_meta_has_identifier, R, Has) ||
          !Has)
        return Fail("reflection with has_identifier false");
      if (!string(Builtin::BI__builtin_meta_identifier_of, R, Out.String))
        return Fail("identifier_of failed");
      Out.Ok = true;
      return Out;
    }
    case NativeQuery::DisplayStringOf:
      if (!string(Builtin::BI__builtin_meta_display_string_of, R, Out.String))
        return Fail("display_string_of failed");
      Out.Ok = true;
      return Out;
    case NativeQuery::MembersOf:
    case NativeQuery::NonstaticDataMembersOf: {
      bool All = Q == NativeQuery::MembersOf;
      SmallVector<ReflectionValue, 16> Members;
      ASTContext &C = Ctx.getASTContext();
      // Unchecked access: null scope and designating class.
      if (!Ctx.runQuery(Builtin::BI__builtin_meta_members_gather,
                        C.getSizeType(), [&](MetaContext &QC) {
                          return gatherMembers(
                              QC, R,
                              All ? MemberQuery::Members
                                  : MemberQuery::NonstaticDataMembers,
                              ReflectionValue(), ReflectionValue(), Members);
                        }))
        return Fail(All ? "neither complete class type nor namespace"
                        : "not a complete class type");
      Out.Infos.assign(Members.begin(), Members.end());
      Out.Ok = true;
      return Out;
    }
    }
    if (!predicate(Pred, R, Out.Bool))
      return Fail("the query failed");
    Out.Ok = true;
    return Out;
  }
};
} // namespace

/// Where an error of the program is reported (the call the program made),
/// and whether this evaluation reports it (an evaluation that does not report
/// fails with a note instead).
static bool reportable(MetaContext &Ctx, SourceLocation &Loc) {
  return Ctx.getRecoverableErrorMode(Loc) ==
         MetaContext::RecoverableErrorMode::Report;
}

/// The result of a call that reported an error: the empty sequence (the
/// program is ill-formed already; GCC reports nothing more either).
static bool recover(MetaContext &Ctx, APValue &Result) {
  Result = APValue(ReflectionValue::makeTokenSequence(
      TokenSequence::createEmpty(Ctx.getASTContext())));
  return true;
}

/// 0 (fn, s): native_call.
static bool evaluateNativeCall(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                               APValue &Result) {
  ASTContext &C = Ctx.getASTContext();
  ReflectionValue FnR = Args[1].getReflection();
  const APValue *SV = &Args[2].getValue();
  if (SV->isStruct() && SV->getStructNumFields() != 0)
    SV = &SV->getStructField(0);
  if (!SV->isReflection() || !SV->getReflection().isTokenSequence()) {
    Ctx.failHard(diag::note_ti_expected_token_sequence) << 0;
    return false;
  }
  const TokenSequence *Seq = SV->getReflection().castAsTokenSequence();

  const FunctionDecl *FD = getFunction(FnR);
  NativeInterface I = FD ? getNativeInterface(FD) : NativeInterface::None;
  // The text interface gets the source text of the argument. <meta> has
  // thrown already if there is none.
  std::string Text;
  if (I != NativeInterface::Structured) {
    MetaSema *MS = Ctx.getMetaSema();
    std::optional<std::string> Source = getSourceText(
        C, Seq->tokens(), MS ? MS->getTranslationUnitTokens() : nullptr);
    if (!Source) {
      Ctx.failHard(diag::note_meta_library_error)
          << "the token sequence is not one piece of source text";
      return false;
    }
    Text = std::move(*Source);
  }

  // Native code runs only in the evaluation the language requires: refused
  // without a note in any other (speculation, the check for a potential
  // constant expression, folding).
  TokenInjectionSema *TIS = Ctx.getEffectsHost();
  if (!TIS) {
    if (Ctx.getEvaluatorKind() == EvaluatorKind::Classic)
      return Ctx.failUnsupported();
    return false;
  }

  SourceLocation Loc;
  bool Report = reportable(Ctx, Loc);
  auto Error = [&](unsigned DiagID) -> DiagnosticBuilder {
    return C.getDiagnostics().Report(Loc, DiagID);
  };
  if (!TIS->nativeCallsEnabled() || !FD || I == NativeInterface::None) {
    if (!Report) {
      Ctx.failHard(diag::note_meta_library_error)
          << "native_call cannot be evaluated here";
      return false;
    }
    if (!TIS->nativeCallsEnabled()) {
      Error(diag::err_native_call_disabled);
    } else if (!FD) {
      std::string Name;
      llvm::raw_string_ostream OS(Name);
      FnR.print(OS, C);
      Error(diag::err_native_call_not_function) << Name;
    } else {
      Error(diag::err_native_call_signature) << declarationText(FD);
    }
    return recover(Ctx, Result);
  }

  MetaNativeQueries Queries(Ctx);
  NativeCallResult R = TIS->nativeCall(FD, I, Seq, Text, Loc, Queries);
  const TokenSequence *Out = nullptr;
  switch (R.K) {
  case NativeCallResult::Error:
    return recover(Ctx, Result);
  case NativeCallResult::Failure:
    Ctx.failFrom(diag::note_meta_library_error,
                 ReflectionValue::makeDeclaration(FD))
        << R.String;
    return false;
  case NativeCallResult::Text: {
    // Lexed like tokenize: no preprocessing, located at the call.
    SmallVector<Token, 16> Toks;
    if (!lexTextAtCall(Ctx, R.String, "<native_call>", Toks))
      return false;
    Out = TokenSequence::create(C, Toks);
    break;
  }
  case NativeCallResult::Tokens:
    Out = R.Seq;
    break;
  }
  if (TokenInjectionDump *Dump = TIS->getInjectionDump()) {
    SourceLocation Site = Ctx.getMetafunctionCallRange().getBegin();
    Dump->record(Dump->levelOf(Site), "native_call",
                 TokenInjectionDump::metafunctionName(FD), /*Entity=*/"",
                 Site, /*Extra=*/"", Out);
  }
  Result = APValue(ReflectionValue::makeTokenSequence(Out));
  return true;
}

/// 1 (p, n): require_native_library.
static bool evaluateRequire(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                            APValue &Result) {
  std::string Name;
  if (!Ctx.readString(1, Args[2].getInt().getZExtValue(), Name))
    return false;
  // As native_call: only in the evaluation the language requires.
  TokenInjectionSema *TIS = Ctx.getEffectsHost();
  if (!TIS) {
    if (Ctx.getEvaluatorKind() == EvaluatorKind::Classic)
      return Ctx.failUnsupported();
    return false;
  }
  SourceLocation Loc;
  if (!reportable(Ctx, Loc)) {
    Ctx.failHard(diag::note_meta_library_error)
        << "require_native_library cannot be evaluated here";
    return false;
  }
  // An error is reported at the call; the evaluation goes on (GCC).
  (void)TIS->requireNativeLibrary(Name, Loc);
  Result = APValue(ReflectionValue());
  return true;
}

bool meta::evaluateNative(unsigned BuiltinID, MetaContext &Ctx,
                          ArrayRef<MetaArg> Args, APValue &Result) {
  int64_t Op = Args[0].getInt().getSExtValue();
  if (BuiltinID == Builtin::BI__builtin_ti_native_query) {
    // 0 (fn): the interface of fn.
    const FunctionDecl *FD = getFunction(Args[1].getReflection());
    NativeInterface I = FD ? getNativeInterface(FD) : NativeInterface::None;
    Result = Ctx.makeInt(I == NativeInterface::Structured ? 2
                         : I == NativeInterface::Text     ? 1
                                                          : 0);
    return true;
  }
  if (Op == 0)
    return evaluateNativeCall(Ctx, Args, Result);
  return evaluateRequire(Ctx, Args, Result);
}
