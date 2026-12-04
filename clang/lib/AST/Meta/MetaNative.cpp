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
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/ExprConcepts.h"
#include "clang/AST/MetaSema.h"
#include "clang/AST/TokenInjectionDump.h"
#include "clang/AST/TokenInjectionSema.h"
#include "clang/AST/TokenSequence.h"
#include "clang/AST/TokenSequenceLexing.h"
#include "clang/AST/Type.h"
#include "clang/Basic/Builtins.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Lex/Token.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/Support/raw_ostream.h"
#include <cstring>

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
// invoke and invoke_info of a structured call (NAT-INVOKE)
//===----------------------------------------------------------------------===//

/// The fundamental types lookup accepts, one spelling each (GCC).
static QualType fundamentalType(const ASTContext &C, StringRef Name) {
  return llvm::StringSwitch<QualType>(Name)
      .Case("void", C.VoidTy)
      .Case("bool", C.BoolTy)
      .Case("char", C.CharTy)
      .Case("signed char", C.SignedCharTy)
      .Case("unsigned char", C.UnsignedCharTy)
      .Case("wchar_t", C.WCharTy)
      .Case("char8_t", C.Char8Ty)
      .Case("char16_t", C.Char16Ty)
      .Case("char32_t", C.Char32Ty)
      .Case("short", C.ShortTy)
      .Case("unsigned short", C.UnsignedShortTy)
      .Case("int", C.IntTy)
      .Case("unsigned", C.UnsignedIntTy)
      .Case("unsigned int", C.UnsignedIntTy)
      .Case("long", C.LongTy)
      .Case("unsigned long", C.UnsignedLongTy)
      .Case("long long", C.LongLongTy)
      .Case("unsigned long long", C.UnsignedLongLongTy)
      .Case("float", C.FloatTy)
      .Case("double", C.DoubleTy)
      .Case("long double", C.LongDoubleTy)
      .Case("decltype(nullptr)", C.NullPtrTy)
      .Default(QualType());
}

/// Evaluates the builtin \p BuiltinID of std::meta on \p R within the
/// evaluation of native_call (MetaContext::runQuery).
static bool runMetaQuery(MetaContext &Ctx, unsigned BuiltinID,
                         QualType ResultType, ReflectionValue R,
                         APValue &Result) {
  ASTContext &C = Ctx.getASTContext();
  auto *E = new (C)
      OpaqueValueExpr(Ctx.getCall()->getExprLoc(), C.MetaInfoTy, VK_PRValue);
  MetaArg Arg(E, APValue(R));
  return Ctx.runQuery(BuiltinID, ResultType, [&](MetaContext &Q) {
    return meta::evaluate(BuiltinID, Q, Arg, Result);
  });
}

/// The text of a string the builtin \p BuiltinID made on \p R
/// (MetaContext::makeStaticString).
static bool runMetaStringQuery(MetaContext &Ctx, unsigned BuiltinID,
                               ReflectionValue R, std::string &Out) {
  ASTContext &C = Ctx.getASTContext();
  APValue V;
  if (!runMetaQuery(Ctx, BuiltinID, C.getPointerType(C.CharTy.withConst()), R,
                    V) ||
      !V.isLValue())
    return false;
  const auto *SL = dyn_cast_if_present<StringLiteral>(
      V.getLValueBase().dyn_cast<const Expr *>());
  if (!SL)
    return false;
  Out = SL->getString().str();
  return true;
}

namespace {
/// invoke, invoke_info and lookup, run within the evaluation of native_call.
class NativeInvoker {
  MetaContext &Ctx;
  ASTContext &C;
  MetaSema &MS;
  SourceLocation Loc;
  /// The prefix of every message: "invoke: NAME" / "invoke_info: NAME".
  std::string Prefix;
  /// The callee of invoke_info as the messages name it (invokeName).
  std::string Shown;
  std::string &Error;
  bool ByName;

  /// display_string_of (R), as the messages of the GCC implementation show a
  /// reflection.
  std::string displayString(ReflectionValue R) {
    std::string S;
    if (!runMetaStringQuery(Ctx, Builtin::BI__builtin_meta_display_string_of,
                            R, S)) {
      llvm::raw_string_ostream OS(S);
      R.print(OS, C);
    }
    return S;
  }

  /// The callee \p R of invoke_info in messages: the qualified name of a
  /// function or function template, the display string of anything else
  /// (the GCC implementation's invoke_name).
  std::string invokeName(ReflectionValue R) {
    const NamedDecl *D = nullptr;
    if (R.isDeclaration())
      D = dyn_cast<FunctionDecl>(R.castAsDeclaration());
    else if (R.isTemplate())
      D = dyn_cast_if_present<FunctionTemplateDecl>(
          R.castAsTemplate().getAsTemplateDecl());
    if (!D)
      return displayString(R);
    std::string N;
    llvm::raw_string_ostream OS(N);
    D->printQualifiedName(OS);
    return N;
  }

  /// A constant of type \p T with the value \p V.
  Expr *constant(QualType T, const APValue &V) {
    return ConstantExpr::Create(
        C, new (C) OpaqueValueExpr(Loc, T, VK_PRValue), V);
  }

  bool fail(const Twine &Why) {
    Error = (Prefix + ": " + Why).str();
    return false;
  }

  /// The declarations \p Path (a::b::c from the global namespace) names.
  bool lookupPath(StringRef Path, SmallVectorImpl<NamedDecl *> &Found,
                  std::string &Why) {
    DeclContext *DC = C.getTranslationUnitDecl();
    Path.consume_front("::");
    SmallVector<StringRef, 4> Parts;
    Path.split(Parts, "::");
    for (unsigned I = 0, N = Parts.size(); I != N; ++I) {
      StringRef Part = Parts[I].trim();
      Found.clear();
      if (Part.empty() ||
          !MS.lookupQualified(DC, DeclarationName(&C.Idents.get(Part)), Found) ||
          Found.empty()) {
        Why = ("'" + Part + "' not found").str();
        return false;
      }
      if (I + 1 == N)
        return true;
      NamedDecl *D = Found.front()->getUnderlyingDecl();
      if (Found.size() == 1 && isa<NamespaceDecl>(D)) {
        DC = cast<NamespaceDecl>(D);
        continue;
      }
      QualType T;
      if (const auto *TD = dyn_cast<TypeDecl>(D); TD && Found.size() == 1)
        T = C.getTypeDeclType(TD);
      CXXRecordDecl *RD = T.isNull() ? nullptr : T->getAsCXXRecordDecl();
      if (!RD || !MS.requireCompleteType(Loc, T)) {
        Why = ("'" + Parts[I] + "' is not a namespace or a class").str();
        return false;
      }
      DC = RD->getDefinition();
    }
    return true;
  }

  /// lookup ("a::b::c"): the reflection of what the name names.
  bool lookup(ArrayRef<NativeValue> Args, NativeValue &Out) {
    if (Args.size() != 1 || Args[0].K != NativeValue::String)
      return fail("takes one string");
    StringRef Name = StringRef(Args[0].S).trim();
    Out.K = NativeValue::Info;
    if (Name == "::") {
      Out.R = ReflectionValue::makeNamespace(C.getTranslationUnitDecl());
      return true;
    }
    if (QualType T = fundamentalType(C, Name); !T.isNull()) {
      Out.R = ReflectionValue::makeType(T);
      return true;
    }
    SmallVector<NamedDecl *, 4> Found;
    std::string Why;
    if (!lookupPath(Name, Found, Why))
      return fail(Name + ": " + Why);
    if (Found.size() != 1) {
      bool Functions = llvm::all_of(Found, [](NamedDecl *D) {
        return isa<FunctionDecl, FunctionTemplateDecl>(D->getUnderlyingDecl());
      });
      return fail(Name + (Functions ? ": an overload set" : ": ambiguous"));
    }
    Out.R = makeDeclReflection(C, Found.front()->getUnderlyingDecl());
    if (Out.R.isNull())
      return fail(Name + ": cannot be reflected");
    return true;
  }

  /// The members \p Name of the class or namespace \p Path.
  bool find(StringRef Path, SmallVectorImpl<NamedDecl *> &Found) {
    std::string Why;
    return lookupPath(Path, Found, Why);
  }

  /// The access context TIN_ACCESS_* \p Which as the GCC implementation
  /// builds it: the value access_context{scope, null} whose scope is the null
  /// reflection (unchecked), the global namespace (unprivileged), or the
  /// scope of access_context::current() in the function that calls
  /// native_call (current; getCurrentAccessScope).
  Expr *accessContext(int64_t Which) {
    if (Which < 0 || Which > 2)
      return nullptr;
    SmallVector<NamedDecl *, 1> Found;
    if (!find("std::meta::access_context", Found) || Found.size() != 1)
      return nullptr;
    const auto *TD = dyn_cast<TypeDecl>(Found.front()->getUnderlyingDecl());
    QualType T = TD ? C.getTypeDeclType(TD) : QualType();
    const CXXRecordDecl *RD = T.isNull() ? nullptr : T->getAsCXXRecordDecl();
    if (!RD || !(RD = RD->getDefinition()) || RD->getNumBases())
      return nullptr;
    SmallVector<const FieldDecl *, 2> Fields(RD->fields().begin(),
                                             RD->fields().end());
    if (Fields.size() != 2 || llvm::any_of(Fields, [&](const FieldDecl *F) {
          return !C.hasSameUnqualifiedType(F->getType(), C.MetaInfoTy);
        }))
      return nullptr;
    ReflectionValue Scope;
    if (Which == 1)
      Scope = ReflectionValue::makeNamespace(C.getTranslationUnitDecl());
    else if (Which == 2 && !getCurrentAccessScope(Ctx, Scope))
      return nullptr;
    APValue V(APValue::UninitStruct(), 0, 2);
    V.getStructField(0) = APValue(Scope);
    V.getStructField(1) = APValue(ReflectionValue());
    return constant(T, V);
  }

  bool argument(const NativeValue &V, unsigned I, MetaSema::InvokeArgument &A,
                std::vector<ReflectionValue> &ArrayStorage,
                ArrayRef<NamedDecl *> Callees) {
    A.K = MetaSema::InvokeArgument::Expression;
    switch (V.K) {
    case NativeValue::List: {
      // A wire value: std::meta::__wire_decode<T> (encoding) for the class
      // type T that the parameter has in every candidate.
      QualType PT = wireParameterType(Callees, I);
      if (PT.isNull() || !isWireType(PT))
        return fail("argument " + Twine(I + 1) +
                    ": a list needs a parameter of a wire type (with "
                    "to_wire, from_wire and wire_check)");
      ReflectionValue Enc;
      if (!buildWire(V, Enc))
        return false;
      if (!(A.E = wireDecode(PT, Enc)))
        return fail("cannot decode argument " + Twine(I + 1));
      return true;
    }
    case NativeValue::Info:
      A.K = MetaSema::InvokeArgument::Reflection;
      A.R = V.R;
      return true;
    case NativeValue::Int:
      A.E = IntegerLiteral::Create(
          C, llvm::APInt(C.getIntWidth(C.LongLongTy), V.I, true),
          C.LongLongTy, Loc);
      return true;
    case NativeValue::UInt:
      A.E = IntegerLiteral::Create(
          C, llvm::APInt(C.getIntWidth(C.UnsignedLongLongTy), V.U),
          C.UnsignedLongLongTy, Loc);
      return true;
    case NativeValue::Double:
      A.E = FloatingLiteral::Create(C, llvm::APFloat(V.D), /*isexact=*/true,
                                    C.DoubleTy, Loc);
      return true;
    case NativeValue::Bool:
      A.E = new (C) CXXBoolLiteralExpr(V.I != 0, C.BoolTy, Loc);
      return true;
    case NativeValue::String: {
      QualType T = C.getStringLiteralArrayType(C.CharTy, V.S.size());
      A.E = StringLiteral::Create(C, V.S, StringLiteralKind::Ordinary,
                                  /*Pascal=*/false, T, Loc);
      return true;
    }
    case NativeValue::Array:
      if (V.Infos.empty())
        return fail("argument " + Twine(I + 1) +
                    ": an empty array cannot be passed");
      ArrayStorage = V.Infos;
      A.K = MetaSema::InvokeArgument::ReflectionArray;
      A.Rs = ArrayStorage;
      return true;
    case NativeValue::Access:
      if (!(A.E = accessContext(V.I)))
        return fail("argument " + Twine(I + 1) +
                    ": not a valid access context");
      return true;
    default:
      return fail("argument " + Twine(I + 1) + ": unknown value kind " +
                  Twine(unsigned(V.K)));
    }
  }

  /// Evaluates \p E quietly; a failure is the message of the GCC
  /// implementation.
  bool evaluate(const Expr *E, APValue &V) {
    MetaContext::QuietOutcome O = Ctx.evaluateQuietly(E, V);
    if (O.Ok)
      return true;
    if (O.What)
      return fail(*O.What);
    if (O.Threw)
      return fail("the function threw an exception");
    return fail("the call is not a constant expression");
  }

  /// A string of static storage the lvalue \p V points to.
  static bool constantString(const ASTContext &C, const APValue &V,
                             std::string &Out) {
    if (!V.isLValue() || V.isNullPointer())
      return false;
    APValue::LValueBase B = V.getLValueBase();
    uint64_t Start = 0;
    if (V.hasLValuePath() && !V.getLValuePath().empty())
      Start = V.getLValuePath().back().getAsArrayIndex();
    if (const auto *SL = dyn_cast_if_present<StringLiteral>(
            B.dyn_cast<const Expr *>())) {
      StringRef S = SL->getString();
      if (Start > S.size())
        return false;
      Out = S.substr(Start).str();
      Out.resize(std::strlen(Out.c_str()));
      return true;
    }
    const APValue *Arr = nullptr;
    if (const auto *TPO = dyn_cast_if_present<TemplateParamObjectDecl>(
            B.dyn_cast<const ValueDecl *>()))
      Arr = &TPO->getValue();
    if (!Arr || !Arr->isArray())
      return false;
    for (uint64_t I = Start, N = Arr->getArraySize(); I < N; ++I) {
      const APValue &E = I < Arr->getArrayInitializedElts()
                             ? Arr->getArrayInitializedElt(I)
                             : Arr->getArrayFiller();
      if (!E.isInt() || E.getInt().isZero())
        return true;
      Out += char(E.getInt().getZExtValue());
    }
    return true;
  }

  /// The failure for a result of a type whose values cannot be reflected.
  bool failNotStructural(QualType T) {
    return fail("the result type '" + T.getAsString(C.getPrintingPolicy()) +
                "' is not a structural type: its value cannot be reflected "
                "(use invoke<R> to get it by value)");
  }

  /// Wraps the result \p E with std::meta::NAME (reflect_constant,
  /// reflect_constant_string, reflect_constant_array) and evaluates it.
  bool reflectResult(StringRef Name, Expr *E, ReflectionValue &R) {
    SmallVector<NamedDecl *, 4> Found;
    MetaSema::InvokeFailure F;
    MetaSema::InvokeArgument A;
    A.E = E;
    Expr *W = find(("std::meta::" + Name).str(), Found)
                  ? MS.buildInvocation(Found, A, Loc, F)
                  : nullptr;
    APValue V;
    if (!W)
      return failNotStructural(E->getType());
    if (!evaluate(W, V))
      return false;
    if (!V.isReflection())
      return fail("cannot reflect the result");
    R = V.getReflection();
    return true;
  }

  static bool isStdClass(QualType T, StringRef Name) {
    const auto *RD = T->getAsCXXRecordDecl();
    return RD && RD->getIdentifier() && RD->getName() == Name &&
           RD->isInStdNamespace();
  }

  /// std::vector<std::meta::info>: only these vectors are ARRAY results (as
  /// the GCC implementation); any other is a class like the rest.
  bool isVectorOfInfo(QualType T) const {
    const auto *Spec =
        dyn_cast_if_present<ClassTemplateSpecializationDecl>(
            T->getAsCXXRecordDecl());
    if (!Spec || !isStdClass(T, "vector"))
      return false;
    const TemplateArgumentList &Args = Spec->getTemplateArgs();
    return Args.size() != 0 &&
           Args[0].getKind() == TemplateArgument::Type &&
           C.hasSameUnqualifiedType(Args[0].getAsType(), C.MetaInfoTy);
  }

  /// A std::source_location result \p E: STRING "file:line:column", read
  /// through file_name(), line() and column() called on its value (the GCC
  /// implementation).
  bool sourceLocation(Expr *E, NativeValue &Out) {
    QualType T = E->getType().getUnqualifiedType();
    APValue V;
    if (!evaluate(E, V))
      return false;
    static const char *const Names[] = {"file_name", "line", "column"};
    NativeValue Parts[3];
    for (unsigned I = 0; I != 3; ++I) {
      SmallVector<NamedDecl *, 2> Found;
      MetaSema::InvokeArgument Object;
      Object.E = constant(T, V);
      MetaSema::InvokeFailure F;
      Expr *Call =
          MS.lookupQualified(T->getAsCXXRecordDecl(),
                             DeclarationName(&C.Idents.get(Names[I])), Found)
              ? MS.buildInvocation(Found, Object, Loc, F)
              : nullptr;
      if (!Call || !result(Call, Parts[I]) ||
          Parts[I].K != (I ? NativeValue::UInt : NativeValue::String) ||
          Parts[I].IsNull) {
        Error.clear();
        return fail("cannot return the source_location");
      }
    }
    Out.K = NativeValue::String;
    Out.S = Parts[0].S + ":" + std::to_string(Parts[1].U) + ":" +
            std::to_string(Parts[2].U);
    return true;
  }

  bool result(Expr *E, NativeValue &Out) {
    QualType T = E->getType();
    if (T->isVoidType()) {
      APValue V;
      if (!evaluate(E, V))
        return false;
      Out.K = NativeValue::None;
      return true;
    }
    if (isWireType(T)) {
      // A wire type: LIST, std::meta::__wire_encode (result).
      Expr *W = wireEncode(E);
      APValue V;
      if (!W)
        return fail("cannot encode the result");
      if (!evaluate(W, V))
        return false;
      if (!V.isReflection())
        return fail("cannot encode the result");
      return readWire(V.getReflection(), Out);
    }
    QualType U = T.getUnqualifiedType();
    if (E->isGLValue() || U->isRecordType()) {
      // Strings and vectors of reflections have kinds of their own; any
      // other class or glvalue result is a reflection (reflect_constant /
      // reflect_object).
      bool Str = isStdClass(U, "basic_string_view") ||
                 isStdClass(U, "basic_string");
      bool Vec = isVectorOfInfo(U);
      if (Str || Vec) {
        ReflectionValue R;
        if (!reflectResult(Str ? "reflect_constant_string"
                               : "reflect_constant_array",
                           E, R))
          return false;
        if (!R.isObject())
          return fail("cannot read the result");
        const APValue &A = R.castAsConstant()->getValue();
        if (Str) {
          Out.K = NativeValue::String;
          APValue::LValuePathEntry Path[] = {
              APValue::LValuePathEntry::ArrayIndex(0)};
          return constantString(C, APValue(A.getLValueBase(),
                                           CharUnits::Zero(), Path, false),
                                Out.S) ||
                 fail("cannot read the result");
        }
        Out.K = NativeValue::Array;
        const auto *TPO = dyn_cast_if_present<TemplateParamObjectDecl>(
            A.getLValueBase().dyn_cast<const ValueDecl *>());
        if (!TPO || !TPO->getValue().isArray())
          return fail("cannot read the result");
        const APValue &Arr = TPO->getValue();
        for (unsigned I = 0, N = Arr.getArraySize(); I != N; ++I) {
          const APValue &El = I < Arr.getArrayInitializedElts()
                                  ? Arr.getArrayInitializedElt(I)
                                  : Arr.getArrayFiller();
          if (!El.isReflection())
            return fail("cannot read the result");
          Out.Infos.push_back(El.getReflection());
        }
        return true;
      }
      if (isClassNamed(U, "member_offset", /*StdMeta=*/true) &&
          !E->isGLValue()) {
        APValue V;
        if (!evaluate(E, V))
          return false;
        if (V.isStruct() && V.getStructNumFields() == 2 &&
            V.getStructField(0).isInt() && V.getStructField(1).isInt()) {
          Out.K = NativeValue::Int;
          Out.I = V.getStructField(0).getInt().getExtValue() *
                      C.getCharWidth() +
                  V.getStructField(1).getInt().getExtValue();
          return true;
        }
      }
      if (isStdClass(U, "source_location") && !E->isGLValue())
        return sourceLocation(E, Out);
      // As the GCC implementation: a class that is not structural fails
      // here, not in reflect_constant.
      if (!E->isGLValue() && !U->isStructuralType())
        return failNotStructural(U);
      Out.K = NativeValue::Info;
      return reflectResult(E->isGLValue() ? "reflect_object"
                                          : "reflect_constant",
                           E, Out.R);
    }
    APValue V;
    if (U->isEnumeralType() && !ByName) {
      if (!evaluate(E, V))
        return false;
      Out.K = NativeValue::Info;
      Out.R = ReflectionValue::makeValue(C, U, V);
      return true;
    }
    if (!evaluate(E, V))
      return false;
    if (C.hasSameType(U, C.MetaInfoTy) && V.isReflection()) {
      Out.K = NativeValue::Info;
      Out.R = V.getReflection();
      return true;
    }
    if (U->isBooleanType() && V.isInt()) {
      Out.K = NativeValue::Bool;
      Out.I = V.getInt().getBoolValue();
      return true;
    }
    if (U->isIntegralOrEnumerationType() && V.isInt()) {
      if (V.getInt().isSigned()) {
        Out.K = NativeValue::Int;
        Out.I = V.getInt().getExtValue();
      } else {
        Out.K = NativeValue::UInt;
        Out.U = V.getInt().getZExtValue();
      }
      return true;
    }
    if (U->isRealFloatingType() && V.isFloat()) {
      bool LosesInfo;
      llvm::APFloat F = V.getFloat();
      F.convert(llvm::APFloat::IEEEdouble(), llvm::APFloat::rmNearestTiesToEven,
                &LosesInfo);
      Out.K = NativeValue::Double;
      Out.D = F.convertToDouble();
      return true;
    }
    if (U->isPointerType() && U->getPointeeType()->isCharType()) {
      Out.K = NativeValue::String;
      if (V.isLValue() && V.isNullPointer()) {
        Out.IsNull = true;
        return true;
      }
      return constantString(C, V, Out.S) ||
             fail("the result does not point to a constant string");
    }
    Out.K = NativeValue::Info;
    Out.R = ReflectionValue::makeValue(C, U, V);
    return true;
  }

  //===--------------------------------------------------------------------===//
  // Wire types (NAT-WIRE): values of class types as lists. In the compiler a
  // value is converted with std::meta::__wire_encode and __wire_decode
  // (<meta>, __meta/wire.h), whose encoding is a reflection: an array object
  // of info for a list, the null reflection for an empty one, reflect_constant
  // of bool, long long, unsigned long long, double or info for a scalar,
  // reflect_constant_string for a string. As the GCC implementation.
  //===--------------------------------------------------------------------===//

  /// A wire type: a class that satisfies std::meta::__wire_type (<meta>),
  /// through its own members or a specialization of std::meta::wire_traits
  /// (which <gtl/wire> makes from gtl::wire<T>). The concept is the one
  /// definition, so that the compiler converts exactly the types that
  /// __wire_encode and __wire_decode accept.
  bool isWireType(QualType T) {
    T = T.getNonReferenceType().getUnqualifiedType();
    if (!T->getAsCXXRecordDecl() || T->isDependentType())
      return false;
    SmallVector<NamedDecl *, 1> Found;
    std::string Why;
    if (!lookupPath("std::meta::__wire_type", Found, Why))
      return false;
    for (NamedDecl *D : Found)
      if (auto *CD = dyn_cast<ConceptDecl>(D->getUnderlyingDecl())) {
        TemplateArgument TArgs[] = {TemplateArgument(T)};
        const auto *CSE = dyn_cast_or_null<ConceptSpecializationExpr>(
            MS.substitute(CD, TArgs, Loc));
        return CSE && CSE->isSatisfied();
      }
    return false;
  }

  /// The type of parameter \p I in every candidate of \p Callees that has
  /// one (references and cv removed); null if they differ, if it is
  /// dependent, or if a pack comes first (the GCC implementation's
  /// invoke_param_type).
  QualType wireParameterType(ArrayRef<NamedDecl *> Callees, unsigned I) {
    QualType Type;
    for (NamedDecl *D : Callees) {
      const FunctionDecl *FD = D->getUnderlyingDecl()->getAsFunction();
      if (!FD)
        continue;
      unsigned NP = FD->getNumParams();
      for (unsigned J = 0; J < I && J < NP; ++J)
        if (FD->getParamDecl(J)->isParameterPack())
          return QualType();
      if (I >= NP)
        continue;
      const ParmVarDecl *P = FD->getParamDecl(I);
      QualType T = P->getType();
      if (P->isParameterPack() || T->isDependentType())
        return QualType();
      T = T.getNonReferenceType().getUnqualifiedType();
      if (!Type.isNull() && !C.hasSameType(Type, T))
        return QualType();
      Type = T;
    }
    return Type;
  }

  /// Reads the encoding \p R into \p Out: a list as List, the scalars as
  /// their kinds.
  bool readWire(ReflectionValue R, NativeValue &Out) {
    Out = NativeValue();
    if (R.isNull()) {
      Out.K = NativeValue::List;
      return true;
    }
    if (R.isValue()) {
      const ReflectedConstant *RC = R.castAsConstant();
      const APValue &V = RC->getValue();
      QualType T = RC->getType();
      if (V.isReflection()) {
        Out.K = NativeValue::Info;
        Out.R = V.getReflection();
        return true;
      }
      if (V.isInt()) {
        if (T->isBooleanType()) {
          Out.K = NativeValue::Bool;
          Out.I = V.getInt().getBoolValue();
        } else if (T->isUnsignedIntegerOrEnumerationType()) {
          Out.K = NativeValue::UInt;
          Out.U = V.getInt().getZExtValue();
        } else {
          Out.K = NativeValue::Int;
          Out.I = V.getInt().getExtValue();
        }
        return true;
      }
      if (V.isFloat()) {
        bool LosesInfo;
        llvm::APFloat F = V.getFloat();
        F.convert(llvm::APFloat::IEEEdouble(),
                  llvm::APFloat::rmNearestTiesToEven, &LosesInfo);
        Out.K = NativeValue::Double;
        Out.D = F.convertToDouble();
        return true;
      }
    } else if (R.isObject()) {
      const ReflectedConstant *RC = R.castAsConstant();
      const APValue &A = RC->getValue();
      const ArrayType *AT = C.getAsArrayType(RC->getType());
      QualType E = AT ? AT->getElementType().getUnqualifiedType() : QualType();
      if (!E.isNull() && C.hasSameType(E, C.CharTy)) {
        APValue::LValuePathEntry Path[] = {
            APValue::LValuePathEntry::ArrayIndex(0)};
        Out.K = NativeValue::String;
        if (constantString(
                C, APValue(A.getLValueBase(), CharUnits::Zero(), Path, false),
                Out.S))
          return true;
      } else if (!E.isNull() && C.hasSameType(E, C.MetaInfoTy)) {
        const auto *TPO = dyn_cast_if_present<TemplateParamObjectDecl>(
            A.getLValueBase().dyn_cast<const ValueDecl *>());
        if (TPO && TPO->getValue().isArray()) {
          const APValue &Arr = TPO->getValue();
          Out.K = NativeValue::List;
          for (unsigned I = 0, N = Arr.getArraySize(); I != N; ++I) {
            const APValue &El = I < Arr.getArrayInitializedElts()
                                    ? Arr.getArrayInitializedElt(I)
                                    : Arr.getArrayFiller();
            NativeValue V;
            if (!El.isReflection() || !readWire(El.getReflection(), V))
              return fail("cannot read the wire encoding");
            Out.Elements.push_back(std::move(V));
          }
          return true;
        }
      }
    }
    return fail("cannot read the wire encoding");
  }

  /// The encoding of \p V (the reverse of readWire); an array is a list of
  /// reflections.
  bool buildWire(const NativeValue &V, ReflectionValue &Out) {
    switch (V.K) {
    case NativeValue::Int:
      Out = ReflectionValue::makeValue(
          C, C.LongLongTy, APValue(C.MakeIntValue(V.I, C.LongLongTy)));
      return true;
    case NativeValue::UInt:
      Out = ReflectionValue::makeValue(
          C, C.UnsignedLongLongTy,
          APValue(C.MakeIntValue(V.U, C.UnsignedLongLongTy)));
      return true;
    case NativeValue::Bool:
      Out = ReflectionValue::makeValue(
          C, C.BoolTy, APValue(C.MakeIntValue(V.I != 0, C.BoolTy)));
      return true;
    case NativeValue::Double:
      Out = ReflectionValue::makeValue(C, C.DoubleTy,
                                       APValue(llvm::APFloat(V.D)));
      return true;
    case NativeValue::Info:
      Out = ReflectionValue::makeValue(C, C.MetaInfoTy, APValue(V.R));
      return true;
    case NativeValue::String: {
      QualType T = C.getStringLiteralArrayType(C.CharTy, V.S.size());
      Expr *E = StringLiteral::Create(C, V.S, StringLiteralKind::Ordinary,
                                      /*Pascal=*/false, T, Loc);
      return reflectResult("reflect_constant_string", E, Out);
    }
    case NativeValue::Array:
    case NativeValue::List: {
      std::vector<ReflectionValue> Elems;
      if (V.K == NativeValue::Array) {
        for (ReflectionValue R : V.Infos)
          Elems.push_back(
              ReflectionValue::makeValue(C, C.MetaInfoTy, APValue(R)));
      } else {
        for (const NativeValue &X : V.Elements) {
          ReflectionValue R;
          if (!buildWire(X, R))
            return false;
          Elems.push_back(R);
        }
      }
      if (Elems.empty()) {
        Out = ReflectionValue();
        return true;
      }
      SmallVector<NamedDecl *, 4> Found;
      MetaSema::InvokeArgument A;
      A.K = MetaSema::InvokeArgument::ReflectionArray;
      A.Rs = Elems;
      MetaSema::InvokeFailure F;
      Expr *W = find("std::meta::reflect_constant_array", Found)
                    ? MS.buildInvocation(Found, A, Loc, F)
                    : nullptr;
      APValue R;
      if (!W)
        return fail("cannot encode the value");
      if (!evaluate(W, R))
        return false;
      if (!R.isReflection())
        return fail("cannot encode the value");
      Out = R.getReflection();
      return true;
    }
    default:
      return fail("a value of kind " + Twine(unsigned(V.K)) +
                  " cannot be sent as a wire element");
    }
  }

  /// std::meta::__wire_decode<T> (Enc), built for evaluation, or null.
  Expr *wireDecode(QualType T, ReflectionValue Enc) {
    SmallVector<NamedDecl *, 2> Found;
    if (!find("std::meta::__wire_decode", Found))
      return nullptr;
    for (NamedDecl *D : Found) {
      auto *FTD = dyn_cast<FunctionTemplateDecl>(D->getUnderlyingDecl());
      if (!FTD)
        continue;
      SmallVector<TemplateArgument, 1> TArgs{
          TemplateArgument(T.getNonReferenceType().getUnqualifiedType())};
      if (!MS.checkTemplateArgumentList(FTD, TArgs,
                                        /*SuppressDiagnostics=*/true, Loc))
        continue;
      FunctionDecl *Spec = MS.substitute(FTD, TArgs, Loc);
      if (!Spec)
        continue;
      NamedDecl *Callee[] = {Spec};
      MetaSema::InvokeArgument A;
      A.E = constant(C.MetaInfoTy, APValue(Enc));
      MetaSema::InvokeFailure F;
      if (Expr *E = MS.buildInvocation(Callee, A, Loc, F))
        return E;
    }
    return nullptr;
  }

  /// std::meta::__wire_encode (E), built for evaluation, or null.
  Expr *wireEncode(Expr *E) {
    SmallVector<NamedDecl *, 2> Found;
    MetaSema::InvokeArgument A;
    A.E = E;
    MetaSema::InvokeFailure F;
    return find("std::meta::__wire_encode", Found)
               ? MS.buildInvocation(Found, A, Loc, F)
               : nullptr;
  }

  /// static_cast<T> (V) of the scalar \p V for the arithmetic or
  /// enumeration type \p T.
  bool scalarValue(QualType T, const NativeValue &V, APValue &Out) {
    bool FromFloat = V.K == NativeValue::Double;
    llvm::APSInt I;
    switch (V.K) {
    case NativeValue::Int:
      I = llvm::APSInt(llvm::APInt(64, V.I, /*isSigned=*/true), false);
      break;
    case NativeValue::UInt:
      I = llvm::APSInt(llvm::APInt(64, V.U), true);
      break;
    case NativeValue::Bool:
      I = llvm::APSInt(llvm::APInt(64, V.I != 0), true);
      break;
    case NativeValue::Double:
      break;
    default:
      return fail("a scalar expected for an arithmetic type");
    }
    if (T->isRealFloatingType()) {
      llvm::APFloat F(V.D);
      if (!FromFloat) {
        F = llvm::APFloat(C.getFloatTypeSemantics(T));
        F.convertFromAPInt(I, I.isSigned(), llvm::APFloat::rmNearestTiesToEven);
      } else {
        bool LosesInfo;
        F.convert(C.getFloatTypeSemantics(T),
                  llvm::APFloat::rmNearestTiesToEven, &LosesInfo);
      }
      Out = APValue(F);
      return true;
    }
    if (T->isBooleanType()) {
      bool B = FromFloat ? !llvm::APFloat(V.D).isZero() : !I.isZero();
      Out = APValue(C.MakeIntValue(B, T));
      return true;
    }
    llvm::APSInt R(C.getIntWidth(T), T->isUnsignedIntegerOrEnumerationType());
    if (FromFloat) {
      bool Exact;
      llvm::APFloat(V.D).convertToInteger(R, llvm::APFloat::rmTowardZero,
                                          &Exact);
    } else {
      R = I.extOrTrunc(R.getBitWidth());
      R.setIsUnsigned(T->isUnsignedIntegerOrEnumerationType());
    }
    Out = APValue(R);
    return true;
  }

  /// The overload set \p Fn names: a function or a function template.
  bool callees(ReflectionValue Fn, SmallVectorImpl<NamedDecl *> &Out) {
    // As the GCC implementation (invoke_callee).
    auto Callable = [&](const FunctionDecl *FD) {
      if (isa<CXXConstructorDecl, CXXDestructorDecl>(FD))
        return fail("'" + Shown + "' is a constructor or destructor");
      if (const auto *MD = dyn_cast<CXXMethodDecl>(FD); MD && !MD->isStatic())
        return fail("'" + Shown + "' is a non-static member function");
      return true;
    };
    if (Fn.isDeclaration()) {
      if (const auto *FD = dyn_cast<FunctionDecl>(Fn.castAsDeclaration())) {
        if (!Callable(FD))
          return false;
        Out.push_back(const_cast<FunctionDecl *>(FD));
        return true;
      }
    } else if (Fn.isTemplate()) {
      if (auto *FTD = dyn_cast_if_present<FunctionTemplateDecl>(
              Fn.castAsTemplate().getAsTemplateDecl())) {
        if (!Callable(FTD->getTemplatedDecl()))
          return false;
        Out.push_back(FTD);
        return true;
      }
    }
    return fail("'" + Shown + "' is not a function or function template");
  }

public:
  NativeInvoker(MetaContext &Ctx, MetaSema &MS, std::string &Error)
      : Ctx(Ctx), C(Ctx.getASTContext()), MS(MS),
        Loc(Ctx.getCall()->getExprLoc()), Error(Error) {}

  bool run(const ReflectionValue *Fn, StringRef Name,
           ArrayRef<NativeValue> Args, NativeValue &Out) {
    ByName = !Fn;
    SmallVector<NamedDecl *, 8> Callees;
    if (ByName) {
      Prefix = ("invoke: " + Name).str();
      if (Name == "lookup")
        return lookup(Args, Out);
      if (!find(("std::meta::" + Name).str(), Callees))
        return fail("not a function of std::meta");
      Prefix = ("invoke: std::meta::" + Name).str();
    } else {
      Shown = invokeName(*Fn);
      Prefix = "invoke_info: " + Shown;
      if (!callees(*Fn, Callees))
        return false;
    }

    SmallVector<MetaSema::InvokeArgument, 8> As(Args.size());
    std::vector<std::vector<ReflectionValue>> Arrays(Args.size());
    for (unsigned I = 0, N = Args.size(); I != N; ++I)
      if (!argument(Args[I], I, As[I], Arrays[I], Callees))
        return false;
    MetaSema::InvokeFailure F;
    Expr *E = MS.buildInvocation(Callees, As, Loc, F);
    if (!E && ByName && F.K == MetaSema::InvokeFailure::NoMatch) {
      // As the GCC implementation's by-name invoke: once more with
      // access_context::unchecked () appended.
      MetaSema::InvokeArgument Unchecked;
      Unchecked.E = accessContext(0);
      if (Unchecked.E) {
        As.push_back(Unchecked);
        E = MS.buildInvocation(Callees, As, Loc, F);
      }
    }
    if (!E) {
      if (F.K == MetaSema::InvokeFailure::NotAValue) {
        std::string D = displayString(Args[F.Arg].R);
        return fail("argument " + Twine(F.Arg + 1) + ": '" + D +
                    "' is not a reflection of a value, object, variable or "
                    "enumerator");
      }
      return fail("no overload matches these arguments (deduction or "
                  "conversion failed)");
    }
    return result(E, Out);
  }

  /// token_value of a wire token: its encoding \p Enc as a List.
  bool readWireEncoding(ReflectionValue Enc, NativeValue &Out) {
    Prefix = "token_value";
    return readWire(Enc, Out);
  }

  /// seq_append_value: the value token of the type \p TypeR with the value
  /// \p V (NativeReflectionQueries::makeValueToken).
  bool makeValueToken(ReflectionValue TypeR, const NativeValue &V,
                      Token &Out) {
    Prefix = "seq_append_value";
    if (!TypeR.isType())
      return fail("the second argument is not a type");
    QualType T = TypeR.castAsType();
    if (isWireType(T)) {
      if (V.K != NativeValue::List)
        return fail("a list expected for a wire type");
      ReflectionValue Enc;
      if (!buildWire(V, Enc))
        return false;
      Expr *Call = wireDecode(T, Enc);
      if (!Call)
        return fail("cannot decode the value");
      // Decoded now, so that a mismatch fails here: the value of a class
      // with allocations is not a constant, its encoding is.
      Expr *Check = wireEncode(Call);
      APValue Ignored;
      if (!Check)
        return fail("cannot decode the value");
      if (!evaluate(Check, Ignored))
        return false;
      Out = TokenSequence::makeWireToken(Call, SourceLocation());
      return true;
    }
    QualType U = T.getCanonicalType().getUnqualifiedType();
    if (U->isArithmeticType() || U->isEnumeralType()) {
      APValue Val;
      if (!scalarValue(U, V, Val))
        return false;
      Out = TokenSequence::makeBoundToken(C, T.getUnqualifiedType(), Val,
                                          SourceLocation());
      return true;
    }
    return fail("'" + T.getAsString(C.getPrintingPolicy()) +
                "' is neither a wire type nor arithmetic");
  }

  /// wire_token: the call std::meta::__wire_decode<T> (Enc).
  Expr *wireToken(QualType T, ReflectionValue Enc) {
    Prefix = "std::meta::wire_token";
    if (Expr *E = wireDecode(T, Enc))
      return E;
    fail("cannot build the call of std::meta::__wire_decode");
    return nullptr;
  }
};
} // namespace

Expr *meta::buildWireDecode(MetaContext &Ctx, QualType T, ReflectionValue Enc,
                            std::string &Error) {
  MetaSema *MS = Ctx.getMetaSema();
  if (!MS) {
    Error = "no semantic analysis here";
    return nullptr;
  }
  return NativeInvoker(Ctx, *MS, Error).wireToken(T, Enc);
}

//===----------------------------------------------------------------------===//
// The reflection questions of a structured call (NAT-REFL)
//===----------------------------------------------------------------------===//

namespace {
/// Answers them with the metafunction builtins, run within the evaluation of
/// native_call (MetaContext::runQuery). The texts of the failures are the
/// GCC implementation's.
class MetaNativeQueries final : public NativeReflectionQueries {
  MetaContext &Ctx;

  bool run(unsigned BuiltinID, QualType ResultType, ReflectionValue R,
           APValue &Result) {
    return runMetaQuery(Ctx, BuiltinID, ResultType, R, Result);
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

  bool string(unsigned BuiltinID, ReflectionValue R, std::string &Out) {
    return runMetaStringQuery(Ctx, BuiltinID, R, Out);
  }

public:
  explicit MetaNativeQueries(MetaContext &Ctx) : Ctx(Ctx) {}

  bool invoke(const ReflectionValue *Fn, StringRef Name,
              ArrayRef<NativeValue> Args, NativeValue &Out,
              std::string &Error) override {
    MetaSema *MS = Ctx.getMetaSema();
    if (!MS) {
      Error = (Fn ? "invoke_info" : "invoke") +
              std::string(": no semantic analysis here");
      return false;
    }
    return NativeInvoker(Ctx, *MS, Error).run(Fn, Name, Args, Out);
  }

  bool readWireEncoding(ReflectionValue Enc, NativeValue &Out,
                        std::string &Error) override {
    MetaSema *MS = Ctx.getMetaSema();
    if (!MS) {
      Error = "token_value: no semantic analysis here";
      return false;
    }
    return NativeInvoker(Ctx, *MS, Error).readWireEncoding(Enc, Out);
  }

  bool makeValueToken(ReflectionValue Type, const NativeValue &V, Token &Out,
                      std::string &Error) override {
    MetaSema *MS = Ctx.getMetaSema();
    if (!MS) {
      Error = "seq_append_value: no semantic analysis here";
      return false;
    }
    return NativeInvoker(Ctx, *MS, Error).makeValueToken(Type, V, Out);
  }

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
