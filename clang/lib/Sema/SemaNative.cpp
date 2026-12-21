//===--- SemaNative.cpp - Native compile-time code
//-------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Native compile-time code (SemaNative.h).
//
//===----------------------------------------------------------------------===//

#include "clang/Sema/SemaNative.h"
#include "NativeCallGuard.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Attr.h"
#include "clang/AST/ConstevalProfiler.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclLookups.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Expr.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/QualTypeNames.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/Basic/GcppPlan.h"
#include "clang/Basic/TargetInfo.h"
#include "clang/Basic/Version.h"
#include "clang/Lex/Preprocessor.h"
#include "clang/Lex/PreprocessorOptions.h"
#include "clang/Options/OptionUtils.h"
#include "clang/Options/Options.h"
#include "clang/Sema/Lookup.h"
#include "clang/Sema/NativeBuildCache.h"
#include "clang/Sema/NativeCallState.h"
#include "clang/Sema/NativeHelper.h"
#include "clang/Sema/NativeLoad.h"
#include "clang/Sema/NativeQuiet.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaProxy.h"
#include "clang/Sema/SemaTokenInjection.h"
#include "clang/Sema/Template.h"
#include "clang/Sema/TemplateDeduction.h"
#include "llvm/ADT/ScopeExit.h"
#include "llvm/Option/Arg.h"
#include "llvm/Option/OptTable.h"
#include "llvm/Support/ConvertUTF.h"
#include "llvm/Support/DynamicLibrary.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/IOSandbox.h"
#include "llvm/Support/MD5.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/Process.h"
#include "llvm/Support/SaveAndRestore.h"
#include "llvm/Support/TimeProfiler.h"
#include "llvm/Support/VirtualFileSystem.h"
#include "llvm/TargetParser/Host.h"
#include <cstdlib>
#include <map>
#include <mutex>

using namespace clang;

SemaNative::SemaNative(Sema &S) : S(S) {}

static thread_local uint64_t CallsRun = 0;
uint64_t SemaNative::callsRun() { return CallsRun; }

void SemaNative::noteTemplateValue(Sema &S, ConstantExpr *CE,
                                   uint64_t CallsBefore) {
  if (CallsRun != CallsBefore && S.CurContext->isDependentContext() &&
      !CE->isInstantiationDependent())
    CE->setNativeTemplateValue();
}

void SemaNative::noteTemplateInitializer(Sema &S, VarDecl *Var,
                                         uint64_t CallsBefore) {
  Expr *Init = Var->getInit();
  const APValue *V = Var->getEvaluatedValue();
  if (CallsRun == CallsBefore || !Var->isTemplated() || !Init || !V ||
      Init->isInstantiationDependent() || Var->getType()->isDependentType() ||
      Var->getType()->isArrayType())
    return;
  auto *CE = dyn_cast<ConstantExpr>(Init);
  if (!CE) {
    // In place: the initializer keeps its evaluation.
    CE = ConstantExpr::Create(S.Context, Init, *V);
    *Var->getInitAddress() = CE;
  } else if (!CE->hasAPValueResult()) {
    CE->SetResult(*V, S.Context);
  }
  CE->setNativeTemplateValue();
}

void SemaNative::recheckConstantInitialization(Sema &S, Decl *D,
                                               uint64_t CallsBefore) {
  auto *Var = dyn_cast<VarDecl>(D);
  if (CallsRun == CallsBefore || !Var || Var->isInvalidDecl() ||
      Var->isConstexpr() || Var->hasAttr<ConstInitAttr>() ||
      !S.getLangOpts().CPlusPlus11)
    return;
  const Expr *Init = Var->getInit();
  if (!Init || Init->isValueDependent() || Var->getType()->isDependentType())
    return;
  // Only a variable checked and found not constant. An evaluation of its
  // value since then failed the same way, and kept no value: forgotten.
  EvaluatedStmt *Eval = Var->getEvaluatedStmt();
  if (!Eval || Eval->HasConstantInitialization || Eval->IsEvaluating ||
      (Eval->WasEvaluated && Eval->Evaluated.hasValue()))
    return;
  Eval->WasEvaluated = false;
  SmallVector<PartialDiagnosticAt, 8> Notes;
  sema::EvalProxy SProxy(S);
  SProxy.setTried();
  if (Var->checkForConstantInitialization(Notes, SProxy)) {
    SProxy.commitEffects();
    noteTemplateInitializer(S, Var, CallsBefore);
  }
}

/// The value of the enumerator \p EC (under the conversion to the
/// underlying type; IgnoreImpCasts would also skip the ConstantExpr).
static ConstantExpr *enumeratorValue(const EnumConstantDecl *EC) {
  const Expr *Init = EC->getInitExpr();
  while (auto *ICE = dyn_cast_or_null<ImplicitCastExpr>(Init))
    Init = ICE->getSubExpr();
  auto *CE = const_cast<ConstantExpr *>(dyn_cast_or_null<ConstantExpr>(Init));
  return CE && CE->hasAPValueResult() ? CE : nullptr;
}

ConstantExpr *SemaNative::keptEnumerator(const EnumConstantDecl *Pattern) {
  while (!ImportedEnumerators.empty()) {
    auto Imported = std::move(ImportedEnumerators);
    ImportedEnumerators.clear();
    ExternalASTSource *Ext = S.Context.getExternalSource();
    for (auto [P, I] : Imported)
      if (ConstantExpr *CE =
              enumeratorValue(cast<EnumConstantDecl>(Ext->GetExternalDecl(I))))
        KeptEnumerators.try_emplace(
            cast<EnumConstantDecl>(Ext->GetExternalDecl(P))->getCanonicalDecl(),
            CE);
  }
  return KeptEnumerators.lookup(Pattern->getCanonicalDecl());
}

void SemaNative::keepEnumerator(const EnumConstantDecl *Pattern,
                                const EnumConstantDecl *Inst) {
  if (ConstantExpr *CE = enumeratorValue(Inst)) {
    KeptEnumerators.try_emplace(Pattern->getCanonicalDecl(), CE);
    OwnKeptEnumerators.push_back({Pattern, Inst});
  }
}

void SemaNative::importKeptEnumerator(GlobalDeclID Pattern, GlobalDeclID Inst) {
  ImportedEnumerators.push_back({Pattern, Inst});
}
SemaNative::~SemaNative() { release(); }

namespace {
/// The libraries loaded in this process (-fnative-calls=in-process), by the
/// set of copies (NativeBuildCache::loadCopy): the user's libraries in load
/// order and the generated ones linked with them. A library that needs
/// another names it by its file name, which finds the one loaded first: two
/// sets of the same names are not loaded at once while it can be helped. A
/// set no compilation holds is unloaded when another is loaded.
struct LoadedLibrarySet {
  std::vector<llvm::sys::DynamicLibrary> Libs, Generated;
  unsigned Holders = 0;
};
struct LoadedLibraries {
  std::mutex M;
  std::map<std::string, LoadedLibrarySet> Sets;
};
LoadedLibraries &loadedLibraries() {
  static LoadedLibraries L;
  return L;
}
void unload(LoadedLibrarySet &Set) {
  for (auto &DL : llvm::reverse(Set.Generated))
    unloadNativeLibrary(DL);
  for (auto &DL : llvm::reverse(Set.Libs))
    unloadNativeLibrary(DL);
  Set.Generated.clear();
  Set.Libs.clear();
}
} // namespace

void SemaNative::release() {
  // The background build of the precompiled header (prepare) is finished
  // here, by the cache's destructor: under -disable-free nothing else joins
  // it, and an exit during it would leave its lock and no header.
  Cache.reset();
  Entries.clear();
  Helper.reset();
  for (LibState &L : Libs)
    if (L == LibState::Loaded)
      L = LibState::NotLoaded;
  LoadedLibs.clear();
  if (HeldLibs) {
    LoadedLibraries &L = loadedLibraries();
    std::lock_guard<std::mutex> Lock(L.M);
    auto It = L.Sets.find(*HeldLibs);
    if (It != L.Sets.end() && It->second.Holders)
      --It->second.Holders;
    HeldLibs.reset();
  }
}

//===----------------------------------------------------------------------===//
// The decorators
//===----------------------------------------------------------------------===//

bool SemaNative::decorate(bool Implementation, Decl *D, StringRef Name,
                          SourceRange Site) {
  enum { NotNamespaceScope, NotConsteval, Consteval, HasBody, NotFunction };
  auto Fail = [&](unsigned Why) {
    S.Diag(Site.getBegin(), diag::err_native_decorate_kind)
        << Implementation << Why;
    return false;
  };
  // wire_as: the name a class is known under.
  if (auto *TD = dyn_cast_or_null<TagDecl>(D)) {
    if (!Name.empty())
      TD->addAttr(TINativeAttr::CreateImplicit(S.Context, Name,
                                               /*Implementation=*/false, Site));
    return true;
  }
  if (!Implementation)
    prepare();
  FunctionDecl *FD = D ? D->getAsFunction() : nullptr;
  if (!FD)
    return Fail(NotFunction);
  if (isa<CXXMethodDecl>(FD) ||
      !FD->getDeclContext()->getRedeclContext()->isFileContext())
    return Fail(NotNamespaceScope);
  if (!Implementation && !FD->isConsteval())
    return Fail(NotConsteval);
  if (Implementation && FD->isConsteval())
    return Fail(Consteval);
  // An implementation may be a declaration: its definition is in another
  // unit of the same native library.
  if (!Implementation &&
      (FD->doesThisDeclarationHaveABody() || FD->willHaveBody()))
    return Fail(HasBody);
  FD->addAttr(
      TINativeAttr::CreateImplicit(S.Context, Name, Implementation, Site));
  if (Implementation) {
    OwnImplementations.push_back(FD);
  } else {
    DeclaresNativeCalls = true;
    // A part of a template that names it is read late.
    if (IdentifierInfo *II = FD->getIdentifier())
      II->setIsTINativeFunction();
  }
  return true;
}

/// The qualified name of \p D as native code writes it: without inline
/// namespaces and unwritten scopes.
static std::string nativeQualifiedName(const NamedDecl *D) {
  PrintingPolicy P(D->getASTContext().getLangOpts());
  P.SuppressInlineNamespace =
      llvm::to_underlying(PrintingPolicy::SuppressInlineNamespaceMode::All);
  P.SuppressUnwrittenScope = true;
  std::string N;
  llvm::raw_string_ostream OS(N);
  D->printQualifiedName(OS, P);
  return N;
}

std::string SemaNative::knownName(const FunctionDecl *FD) {
  if (const FunctionDecl *P = FD->getTemplateInstantiationPattern())
    FD = P;
  for (const FunctionDecl *R : FD->redecls())
    if (const auto *A = R->getAttr<TINativeAttr>())
      if (!A->getName().empty())
        return A->getName().str();
  return nativeQualifiedName(FD);
}

//===----------------------------------------------------------------------===//
// __builtin_ti_native_ref
//===----------------------------------------------------------------------===//

/// The namespace std::meta, or null: also where it is not visible, since a
/// call may be formed where <meta> was not included (a macro call in an
/// importer of the module that declares the macro).
static NamespaceDecl *getMetaNamespace(Sema &S, SourceLocation) {
  return S.TokenInjection().literalMetaNamespace();
}

void SemaNative::libraryDecls(SmallVectorImpl<const NamedDecl *> &Decls) {
  if (!DeclaresNativeCalls)
    return;
  NamespaceDecl *Meta = getMetaNamespace(S, SourceLocation());
  if (!Meta)
    return;
  for (auto Lookup : Meta->getPrimaryContext()->lookups())
    for (NamedDecl *ND : Lookup)
      if (isa<FunctionDecl, FunctionTemplateDecl>(ND))
        Decls.push_back(ND);
}

/// Looks up \p R in std::meta (\p Meta, null if <meta> was not included),
/// also where the name is not visible.
static bool lookUpInMeta(Sema &S, NamespaceDecl *Meta, LookupResult &R) {
  R.setAllowHidden(true);
  return Meta && S.LookupQualifiedName(R, Meta);
}

/// A string literal of \p Text, of the character type \p CharTy.
static StringLiteral *makeStringLiteral(Sema &S, StringRef Text,
                                        QualType CharTy, SourceLocation Loc) {
  QualType StrTy = S.Context.getStringLiteralArrayType(CharTy, Text.size());
  return StringLiteral::Create(S.Context, Text, StringLiteralKind::Ordinary,
                               /*Pascal=*/false, StrTy, Loc);
}

/// std::meta::__native_call<R, P...> (\p R, looked up) for the native
/// function \p FD: its return type and its parameter types as declared, up
/// to a pack (deduced). A reference stays a reference, sent with wire<R>.
static ExprResult nativeCallCallee(Sema &S, FunctionDecl *FD, LookupResult &R,
                                   SourceLocation Loc) {
  QualType RetTy = FD->getReturnType();
  TemplateArgumentListInfo TArgs(Loc, Loc);
  TArgs.addArgument(TemplateArgumentLoc(
      TemplateArgument(RetTy), S.Context.getTrivialTypeSourceInfo(RetTy, Loc)));
  for (QualType PT :
       FD->getType()->castAs<FunctionProtoType>()->getParamTypes()) {
    if (isa<PackExpansionType>(PT))
      break;
    TArgs.addArgument(TemplateArgumentLoc(
        TemplateArgument(PT), S.Context.getTrivialTypeSourceInfo(PT, Loc)));
  }
  CXXScopeSpec SS;
  return S.BuildTemplateIdExpr(SS, SourceLocation(), R,
                               /*RequiresADL=*/false, &TArgs);
}

/// std::meta::__native_values(v...) (\p Values, looked up) of the values of
/// the non-type template parameters of \p FD, in order: a value argument is
/// sent like a function argument.
static ExprResult templateParameterValues(Sema &S, FunctionDecl *FD,
                                          LookupResult &Values,
                                          SourceLocation Loc) {
  SmallVector<Expr *, 4> Args;
  if (FunctionTemplateDecl *FT = FD->getDescribedFunctionTemplate()) {
    for (NamedDecl *ND : *FT->getTemplateParameters()) {
      auto *NTTP = dyn_cast<NonTypeTemplateParmDecl>(ND);
      if (!NTTP)
        continue;
      CXXScopeSpec NoSS;
      ExprResult E = S.BuildDeclarationNameExpr(
          NoSS, DeclarationNameInfo(NTTP->getDeclName(), Loc), NTTP);
      if (!E.isInvalid() && NTTP->isParameterPack())
        E = S.ActOnPackExpansion(E.get(), Loc);
      if (E.isInvalid())
        return ExprError();
      Args.push_back(E.get());
    }
  }
  CXXScopeSpec SS;
  ExprResult Fn = S.BuildDeclarationNameExpr(SS, Values, /*NeedsADL=*/false);
  if (Fn.isInvalid())
    return ExprError();
  return S.BuildCallExpr(nullptr, Fn.get(), Loc, Args, Loc);
}

/// Adds the parameters of \p FD to \p Args, a pack expanded.
static bool addParameterArguments(Sema &S, FunctionDecl *FD, SourceLocation Loc,
                                  SmallVectorImpl<Expr *> &Args) {
  for (ParmVarDecl *P : FD->parameters()) {
    QualType T = P->getType();
    bool Pack = P->isParameterPack();
    if (Pack)
      T = T->castAs<PackExpansionType>()->getPattern();
    Expr *E = S.BuildDeclRefExpr(P, T.getNonReferenceType(), VK_LValue, Loc);
    if (Pack) {
      ExprResult X = S.ActOnPackExpansion(E, Loc);
      if (X.isInvalid())
        return false;
      E = X.get();
    }
    Args.push_back(E);
  }
  return true;
}

ExprResult SemaNative::buildBody(CallExpr *Call) {
  SourceLocation Loc = Call->getBeginLoc();
  auto *FD = dyn_cast_or_null<FunctionDecl>(S.CurContext);
  const TINativeAttr *A = FD ? FD->getAttr<TINativeAttr>() : nullptr;
  if (!A || A->getImplementation()) {
    S.Diag(Loc, diag::err_native_ref_misuse)
        << "only in the body of a function decorated with native_consteval";
    return ExprError();
  }
  NamespaceDecl *Meta = getMetaNamespace(S, Loc);
  LookupResult R(S, &S.Context.Idents.get("__native_call"), Loc,
                 Sema::LookupOrdinaryName);
  if (!lookUpInMeta(S, Meta, R) || R.empty()) {
    S.Diag(Loc, diag::err_native_ref_misuse)
        << "std::meta::__native_call is not declared (include <meta>)";
    return ExprError();
  }
  ExprResult Callee = nativeCallCallee(S, FD, R, Loc);
  if (Callee.isInvalid())
    return ExprError();
  // The function's qualified name, for the errors of its types.
  SmallVector<Expr *, 4> Args = {makeStringLiteral(
      S, FD->getQualifiedNameAsString(), S.Context.CharTy, Loc)};
  LookupResult VR(S, &S.Context.Idents.get("__native_values"), Loc,
                  Sema::LookupOrdinaryName);
  if (!lookUpInMeta(S, Meta, VR) || VR.empty()) {
    S.Diag(Loc, diag::err_native_ref_misuse)
        << "std::meta::__native_values is not declared (include <meta>)";
    return ExprError();
  }
  ExprResult Values = templateParameterValues(S, FD, VR, Loc);
  if (Values.isInvalid())
    return ExprError();
  Args.push_back(Values.get());
  if (!addParameterArguments(S, FD, Loc, Args))
    return ExprError();
  return S.BuildCallExpr(nullptr, Callee.get(), Loc, Args, Loc);
}

/// The type T of an argument (T *)nullptr.
static QualType pointeeOfArg(CallExpr *Call) {
  if (Call->getNumArgs() != 2)
    return QualType();
  const auto *PT = Call->getArg(1)->getType()->getAs<PointerType>();
  return PT ? PT->getPointeeType() : QualType();
}

ExprResult SemaNative::typeName(CallExpr *Call) {
  SourceLocation Loc = Call->getBeginLoc();
  QualType T = pointeeOfArg(Call);
  if (T.isNull()) {
    S.Diag(Loc, diag::err_native_ref_misuse) << "expected (T *)nullptr";
    return ExprError();
  }
  return makeStringLiteral(S, printType(T), S.Context.CharTy.withConst(), Loc);
}

ExprResult SemaNative::crossingTypes(CallExpr *Call, unsigned Which) {
  SourceLocation Loc = Call->getBeginLoc();
  NamespaceDecl *Meta = getMetaNamespace(S, Loc);
  auto Find = [&](StringRef Name) -> ClassTemplateDecl * {
    LookupResult R(S, &S.Context.Idents.get(Name), Loc,
                   Sema::LookupOrdinaryName);
    if (!lookUpInMeta(S, Meta, R))
      return nullptr;
    R.suppressDiagnostics();
    return R.getAsSingle<ClassTemplateDecl>();
  };
  ClassTemplateDecl *Wire = Find("wire"), *List = Find("__native_types");
  if (!Wire || !List) {
    S.Diag(Loc, diag::err_native_ref_misuse)
        << "std::meta::wire is not declared (include <meta>)";
    return ExprError();
  }
  TemplateArgumentListInfo TArgs(Loc, Loc);
  llvm::SmallPtrSet<const Type *, 16> Seen;
  for (ClassTemplateSpecializationDecl *Spec : Wire->specializations()) {
    if (!Spec->hasDefinition() || Spec->getTemplateArgs().size() != 1 ||
        Spec->getTemplateArgs()[0].getKind() != TemplateArgument::Type)
      continue;
    QualType T = Spec->getTemplateArgs()[0].getAsType();
    const Type *CT = S.Context.getCanonicalType(T).getTypePtr();
    if (T->isDependentType() || T->isVoidType() || T->isPointerType() ||
        T->isReferenceType() || T.hasQualifiers() || !Seen.insert(CT).second)
      continue;
    if (Which == 3) {
      CrossingSnapshot.insert(CT);
      continue;
    }
    if (Which && CrossingSnapshot.contains(CT) != (Which == 2))
      continue;
    TArgs.addArgument(TemplateArgumentLoc(
        TemplateArgument(T), S.Context.getTrivialTypeSourceInfo(T, Loc)));
  }
  if (Which == 3)
    return IntegerLiteral::Create(S.Context, llvm::APInt(32, 0),
                                  S.Context.IntTy, Loc);
  QualType ListTy = S.CheckTemplateIdType(
      ElaboratedTypeKeyword::None, TemplateName(List), Loc, TArgs,
      /*Scope=*/nullptr, /*ForNestedNameSpecifier=*/false);
  if (ListTy.isNull())
    return ExprError();
  return S.BuildCXXTypeConstructExpr(
      S.Context.getTrivialTypeSourceInfo(ListTy, Loc), Loc, {}, Loc,
      /*ListInitialization=*/true);
}

/// The template arguments \p Args with each pack replaced by its elements.
static void flattenPacks(ArrayRef<TemplateArgument> Args,
                         SmallVectorImpl<TemplateArgument> &Flat) {
  for (const TemplateArgument &A : Args) {
    if (A.getKind() == TemplateArgument::Pack)
      flattenPacks(A.pack_elements(), Flat);
    else
      Flat.push_back(A);
  }
}

std::string SemaNative::printFunctionType(const FunctionProtoType *FT,
                                          StringRef Declarator, bool Native) {
  std::string R =
      printType(FT->getReturnType(), Native) + " " + Declarator.str() + "(";
  for (unsigned I = 0, N = FT->getNumParams(); I != N; ++I)
    R += (I ? ", " : "") + printType(FT->getParamType(I), Native);
  return R + ")";
}

std::string
SemaNative::printSpecialization(const ClassTemplateSpecializationDecl *Spec,
                                const PrintingPolicy &P, bool Native) {
  std::string R;
  llvm::raw_string_ostream OS(R);
  OS << "::";
  Spec->getSpecializedTemplate()->printQualifiedName(OS, P);
  OS << "<";
  SmallVector<TemplateArgument, 4> Args;
  flattenPacks(Spec->getTemplateArgs().asArray(), Args);
  for (size_t I = 0; I != Args.size(); ++I) {
    if (I)
      OS << ", ";
    if (Args[I].getKind() == TemplateArgument::Type)
      OS << printType(Args[I].getAsType(), Native);
    else
      Args[I].print(P, OS, /*IncludeType=*/true);
  }
  OS << ">";
  return R;
}

std::string SemaNative::printType(QualType T, bool Native) {
  // Types are spelled by the names they are known under: a class given a
  // name by wire_as by that name, everything else by its fully qualified
  // name; template arguments likewise.
  T = T.getCanonicalType();
  PrintingPolicy P(S.Context.getLangOpts());
  P.FullyQualifiedName = true;
  P.SuppressScope = false;
  P.SuppressTagKeyword = true;
  P.SuppressUnwrittenScope = true;
  std::string Quals;
  if (T.isConstQualified())
    Quals += " const";
  if (T.isVolatileQualified())
    Quals += " volatile";
  // The reflection types have their native counterparts by the language,
  // whatever the translation unit of the call included: a macro call needs
  // no <meta> where it is written.
  if (Native && T->isMetaInfoType())
    return "::std::meta::native::info" + Quals;
  if (Native && isTokenSequence(T.getUnqualifiedType()))
    return "::std::meta::native::token_sequence" + Quals;
  if (const auto *FT = T->getAs<FunctionProtoType>())
    return printFunctionType(FT, "", Native);
  if (const auto *PT = T->getAs<PointerType>()) {
    QualType Pointee = PT->getPointeeType();
    if (const auto *FT = Pointee->getAs<FunctionProtoType>())
      return printFunctionType(FT, "(*)", Native) + Quals;
    return printType(Pointee, Native) + " *" + Quals;
  }
  const TagDecl *TD = T->getAsTagDecl();
  if (!TD)
    return TypeName::getFullyQualifiedName(T, S.Context, P,
                                           /*WithGlobalNsPrefix=*/true);
  if (const auto *A = TD->getAttr<TINativeAttr>())
    if (!A->getName().empty()) {
      StringRef N = A->getName();
      N.consume_front("::");
      return "::" + N.str() + Quals;
    }
  if (const auto *Spec = dyn_cast<ClassTemplateSpecializationDecl>(TD))
    return printSpecialization(Spec, P, Native) + Quals;
  // A canonical class type has no written scope, so the global prefix is not
  // added by getFullyQualifiedName: add it here (::app::plain).
  std::string N = TypeName::getFullyQualifiedName(
      T.getUnqualifiedType(), S.Context, P, /*WithGlobalNsPrefix=*/true);
  if (!StringRef(N).starts_with("::"))
    N = "::" + N;
  return N + Quals;
}

QualType SemaNative::programTranslation(QualType T, SourceLocation Loc) {
  // std::meta::__native_translation<T>::type, instantiated here: the
  // translate_wire<T> visible where the native call is formed.
  LookupResult R(S, &S.Context.Idents.get("__native_translation"), Loc,
                 Sema::LookupOrdinaryName);
  if (!lookUpInMeta(S, getMetaNamespace(S, Loc), R))
    return T;
  auto *CT = R.getAsSingle<ClassTemplateDecl>();
  if (!CT)
    return T;
  TemplateArgumentListInfo TArgs(Loc, Loc);
  TArgs.addArgument(TemplateArgumentLoc(
      TemplateArgument(T), S.Context.getTrivialTypeSourceInfo(T, Loc)));
  QualType Inst = S.CheckTemplateIdType(ElaboratedTypeKeyword::None,
                                        TemplateName(CT), Loc, TArgs,
                                        /*Scope=*/nullptr,
                                        /*ForNestedNameSpecifier=*/false);
  if (Inst.isNull() || !S.isCompleteType(Loc, Inst))
    return T;
  auto *RD = Inst->getAsCXXRecordDecl();
  if (!RD)
    return T;
  LookupResult TR(S, &S.Context.Idents.get("type"), Loc,
                  Sema::LookupOrdinaryName);
  if (!S.LookupQualifiedName(TR, RD))
    return T;
  auto *TND = TR.getAsSingle<TypedefNameDecl>();
  return TND ? TND->getUnderlyingType() : T;
}

std::string SemaNative::nativeSpelling(QualType T, SourceLocation Loc) {
  // What the native code has where the call has T: T itself, or the
  // type translate_wire<T> names where the call is formed. translate_wire is
  // the compiler's only: the native code does not see it.
  return printType(programTranslation(T, Loc), /*Native=*/true);
}

QualType SemaNative::typeNamed(StringRef Name) {
  // Parsed as a type at global scope, quietly; it is the type known under
  // Name only if it is spelled back the same (a class given a name by
  // wire_as has an alias of that name).
  if (!S.ParseTypeFromStringCallback || Name.empty())
    return QualType();
  DiagnosticsEngine &D = S.getDiagnostics();
  bool Suppressed = D.getSuppressAllDiagnostics();
  D.setSuppressAllDiagnostics(true);
  TypeResult R =
      S.ParseTypeFromStringCallback(Name, "<native type>", SourceLocation());
  D.setSuppressAllDiagnostics(Suppressed);
  if (R.isInvalid() || !R.get())
    return QualType();
  QualType T = Sema::GetTypeFromParser(R.get());
  if (T.isNull() || printType(T) != Name)
    return QualType();
  return T;
}

TemplateDecl *SemaNative::lookupTemplate(StringRef Name, SourceLocation Loc) {
  SmallVector<StringRef, 4> Parts;
  Name.consume_front("::");
  Name.split(Parts, "::");
  DeclContext *DC = S.Context.getTranslationUnitDecl();
  for (unsigned I = 0, N = Parts.size(); I != N; ++I) {
    LookupResult R(S, &S.Context.Idents.get(Parts[I]), Loc,
                   I + 1 == N ? Sema::LookupOrdinaryName
                              : Sema::LookupNestedNameSpecifierName);
    S.LookupQualifiedName(R, DC);
    NamedDecl *ND = R.getAsSingle<NamedDecl>();
    if (!ND)
      return nullptr;
    ND = ND->getUnderlyingDecl();
    if (I + 1 == N)
      return dyn_cast<TemplateDecl>(ND);
    auto *Inner = dyn_cast<DeclContext>(ND);
    if (!Inner)
      return nullptr;
    DC = Inner;
  }
  return nullptr;
}

/// The template arguments of __builtin_ti_native_ref(2), Call's arguments
/// from the fourth on: __tin_type<T>{} (NativeUnitPrelude) for a type T, a
/// string literal for a template by its qualified name, else the value.
bool SemaNative::implementationTemplateArgs(CallExpr *Call,
                                            TemplateArgumentListInfo &TArgs) {
  SourceLocation Loc = Call->getBeginLoc();
  for (unsigned I = 3, N = Call->getNumArgs(); I != N; ++I) {
    Expr *E = Call->getArg(I);
    QualType T = E->getType();
    const auto *Spec = dyn_cast_or_null<ClassTemplateSpecializationDecl>(
        T->getAsCXXRecordDecl());
    if (const auto *TN = dyn_cast<StringLiteral>(E->IgnoreParenImpCasts())) {
      TemplateDecl *TD = lookupTemplate(TN->getString(), Loc);
      if (!TD) {
        S.Diag(Loc, diag::err_native_no_type) << TN->getString();
        return false;
      }
      TArgs.addArgument(
          TemplateArgumentLoc(S.Context, TemplateArgument(TemplateName(TD)),
                              Loc, NestedNameSpecifierLoc(), Loc));
    } else if (Spec && Spec->getIdentifier() &&
               Spec->getName() == "__tin_type" &&
               Spec->getDeclContext()->isTranslationUnit()) {
      QualType A = Spec->getTemplateArgs()[0].getAsType();
      TArgs.addArgument(TemplateArgumentLoc(
          TemplateArgument(A), S.Context.getTrivialTypeSourceInfo(A, Loc)));
    } else {
      TArgs.addArgument(
          TemplateArgumentLoc(TemplateArgument(E, /*IsCanonical=*/false), E));
    }
  }
  return true;
}

/// The native implementations known under \p Name, looked up from the
/// global namespace: functions, or with \p IsSpecialization the functions
/// of function templates. False after an error if there is none.
bool SemaNative::implementationsNamed(StringRef Name, bool IsSpecialization,
                                      SourceLocation Loc,
                                      SmallVectorImpl<FunctionDecl *> &Found) {
  SmallVector<StringRef, 4> Parts;
  Name.split(Parts, "::");
  DeclContext *DC = S.Context.getTranslationUnitDecl();
  for (StringRef Part : ArrayRef<StringRef>(Parts).drop_back()) {
    LookupResult NS(S, &S.Context.Idents.get(Part), Loc,
                    Sema::LookupNamespaceName);
    S.LookupQualifiedName(NS, DC);
    auto *ND = NS.getAsSingle<NamespaceDecl>();
    if (!ND) {
      S.Diag(Loc, diag::err_native_no_function) << Name;
      return false;
    }
    DC = ND;
  }
  LookupResult R(S, &S.Context.Idents.get(Parts.back()), Loc,
                 Sema::LookupOrdinaryName);
  S.LookupQualifiedName(R, DC);
  for (NamedDecl *ND : R) {
    NamedDecl *U = ND->getUnderlyingDecl();
    FunctionDecl *FD = nullptr;
    if (!IsSpecialization)
      FD = dyn_cast<FunctionDecl>(U);
    else if (auto *FTD = dyn_cast<FunctionTemplateDecl>(U))
      FD = FTD->getTemplatedDecl();
    if (!FD)
      continue;
    const TINativeAttr *A = nullptr;
    for (const FunctionDecl *Rd : FD->redecls())
      if ((A = Rd->getAttr<TINativeAttr>()))
        break;
    if (!A || !A->getImplementation() ||
        (!A->getName().empty() && A->getName() != Name))
      continue;
    Found.push_back(FD);
  }
  if (Found.empty())
    S.Diag(Loc, diag::err_native_no_function) << Name;
  return !Found.empty();
}

/// The specialization of the function template of \p FD for exactly the
/// arguments \p TArgs and the type \p Want; null if there is none.
FunctionDecl *
SemaNative::implementationSpecialization(FunctionDecl *FD,
                                         const TemplateArgumentListInfo &TArgs,
                                         QualType Want, SourceLocation Loc) {
  FunctionTemplateDecl *FTD = FD->getDescribedFunctionTemplate();
  TemplateParameterList *TPL = FTD->getTemplateParameters();
  // The arguments come flattened. A pack followed by other template
  // parameters would take them all: give the arguments up to the end of that
  // pack; the parameters after it are deduced from the type (or have
  // defaults), as where the program calls it.
  TemplateArgumentListInfo Explicit = TArgs;
  for (unsigned I = 0, N = TPL->size(); I + 1 < N; ++I) {
    if (!TPL->getParam(I)->isTemplateParameterPack())
      continue;
    unsigned After = N - 1 - I;
    if (TArgs.size() >= I + After) {
      Explicit = TemplateArgumentListInfo(Loc, Loc);
      for (unsigned J = 0, E = TArgs.size() - After; J != E; ++J)
        Explicit.addArgument(TArgs[J]);
    }
    break;
  }
  FunctionDecl *Spec = nullptr;
  sema::TemplateDeductionInfo Info(Loc);
  if (S.DeduceTemplateArguments(FTD, &Explicit, Want, Spec, Info,
                                /*IsAddressOfFunction=*/true) !=
          TemplateDeductionResult::Success ||
      !Spec || Spec->getTemplateSpecializationArgs()->size() != TPL->size())
    return nullptr;
  return Spec;
}

ExprResult SemaNative::findImplementation(CallExpr *Call,
                                          bool IsSpecialization) {
  SourceLocation Loc = Call->getBeginLoc();
  const auto *Lit =
      Call->getNumArgs() >= 3
          ? dyn_cast<StringLiteral>(Call->getArg(1)->IgnoreParenImpCasts())
          : nullptr;
  const auto *PT =
      Lit ? Call->getArg(2)->getType()->getAs<PointerType>() : nullptr;
  const FunctionProtoType *FnTy =
      PT ? PT->getPointeeType()->getAs<FunctionProtoType>() : nullptr;
  if (!FnTy) {
    S.Diag(Loc, diag::err_native_ref_misuse)
        << "expected a name and a function pointer type";
    return ExprError();
  }
  StringRef Name = Lit->getString();
  TemplateArgumentListInfo TArgs(Loc, Loc);
  SmallVector<FunctionDecl *, 4> Candidates;
  if (!implementationTemplateArgs(Call, TArgs) ||
      !implementationsNamed(Name, IsSpecialization, Loc, Candidates))
    return ExprError();
  QualType Want(FnTy, 0);
  for (FunctionDecl *FD : Candidates) {
    if (IsSpecialization &&
        !(FD = implementationSpecialization(FD, TArgs, Want, Loc)))
      continue;
    if (!S.Context.hasSameFunctionTypeIgnoringExceptionSpec(FD->getType(),
                                                            Want))
      continue;
    S.MarkFunctionReferenced(Loc, FD);
    return S.BuildDeclRefExpr(FD, FD->getType(), VK_LValue, Loc);
  }
  S.Diag(Loc, diag::err_native_no_signature) << Name << printType(Want);
  for (FunctionDecl *FD : Candidates)
    S.Diag(FD->getLocation(), diag::note_native_candidate)
        << Name << printType(FD->getType());
  return ExprError();
}

/// __builtin_ti_native_ref(6, (T *)nullptr): whether the class T has the
/// shape the standard structural rule asks of the class itself
/// (Sema::isStructuralClassShape), a bool.
static ExprResult structuralClassShape(Sema &S, CallExpr *Call) {
  SourceLocation Loc = Call->getBeginLoc();
  QualType T = pointeeOfArg(Call);
  if (T.isNull()) {
    S.Diag(Loc, diag::err_native_ref_misuse) << "expected (T *)nullptr";
    return ExprError();
  }
  const CXXRecordDecl *RD = T->getAsCXXRecordDecl();
  if (RD && !S.RequireCompleteType(Loc, T, diag::err_incomplete_type))
    RD = RD->getDefinition();
  else
    RD = nullptr;
  return CXXBoolLiteralExpr::Create(
      S.Context, RD && S.isStructuralClassShape(RD), S.Context.BoolTy, Loc);
}

ExprResult SemaNative::checkRef(CallExpr *Call) {
  for (const Expr *Arg : Call->arguments())
    if (Arg->isTypeDependent() || Arg->isValueDependent())
      return Call;
  if (Call->getNumArgs() < 1) {
    S.Diag(Call->getBeginLoc(), diag::err_native_ref_misuse)
        << "expected an operation";
    return ExprError();
  }
  llvm::APSInt Op;
  if (S.BuiltinConstantArg(Call, 0, Op))
    return ExprError();
  if (Op == 0 && Call->getNumArgs() == 1)
    return buildBody(Call);
  // 1: a function; 2: a specialization of a function template, with all its
  // template arguments (none, for an empty pack).
  if (Op == 1 || Op == 2)
    return findImplementation(Call, Op == 2);
  if (Op == 3)
    return typeName(Call);
  // 4: the crossing types; with a third argument 1 those that are not in
  // the snapshot, 2 those in it. 5: take the snapshot (an int 0).
  if (Op == 4 && Call->getNumArgs() <= 3) {
    llvm::APSInt Which(32);
    if (Call->getNumArgs() == 3 && S.BuiltinConstantArg(Call, 2, Which))
      return ExprError();
    if (Which.getZExtValue() <= 2)
      return crossingTypes(Call, Which.getZExtValue());
  }
  if (Op == 5 && Call->getNumArgs() == 1) {
    CrossingSnapshot.clear();
    return crossingTypes(Call, 3);
  }
  if (Op == 6)
    return structuralClassShape(S, Call);
  S.Diag(Call->getBeginLoc(), diag::err_native_ref_misuse)
      << "operation " + std::to_string(Op.getSExtValue()) + " does not exist";
  return ExprError();
}

//===----------------------------------------------------------------------===//
// Calls
//===----------------------------------------------------------------------===//

/// The DLLs a PE image imports (empty if \p Image is not one).
static std::vector<std::string> peImports(StringRef Image) {
  std::vector<std::string> Names;
  auto U16 = [&](size_t O) -> uint32_t {
    return O + 2 <= Image.size() ? uint32_t(uint8_t(Image[O])) |
                                       uint32_t(uint8_t(Image[O + 1])) << 8
                                 : 0;
  };
  auto U32 = [&](size_t O) -> uint32_t {
    return O + 4 <= Image.size() ? U16(O) | U16(O + 2) << 16 : 0;
  };
  if (Image.size() < 0x40 || !Image.starts_with("MZ"))
    return Names;
  size_t PE = U32(0x3c);
  if (Image.substr(PE, 4) != StringRef("PE\0\0", 4))
    return Names;
  size_t COFF = PE + 4;
  unsigned NumSections = U16(COFF + 2);
  size_t Opt = COFF + 20;
  size_t OptSize = U16(COFF + 16);
  bool PE32Plus = U16(Opt) == 0x20b;
  size_t DataDirs = Opt + (PE32Plus ? 112 : 96);
  uint32_t ImportRVA = U32(DataDirs + 8);
  size_t Sections = Opt + OptSize;
  auto ToOffset = [&](uint32_t RVA) -> size_t {
    for (unsigned I = 0; I != NumSections; ++I) {
      size_t S = Sections + I * 40;
      uint32_t VSize = U32(S + 8), VAddr = U32(S + 12), RawPtr = U32(S + 20),
               RawSize = U32(S + 16);
      if (RVA >= VAddr && RVA < VAddr + std::max(VSize, RawSize))
        return RVA - VAddr + RawPtr;
    }
    return 0;
  };
  if (!ImportRVA)
    return Names;
  for (size_t D = ToOffset(ImportRVA); D && D + 20 <= Image.size(); D += 20) {
    uint32_t NameRVA = U32(D + 12);
    if (!NameRVA)
      break;
    size_t N = ToOffset(NameRVA);
    if (!N || N >= Image.size())
      break;
    Names.push_back(
        Image.substr(N).take_until([](char C) { return !C; }).str());
  }
  return Names;
}

/// The library \p Lib needs that could not be loaded, to name it when \p Lib
/// fails to load: from the loader's message on ELF systems, from the DLLs a
/// PE image imports that are found where the loader looks: neither in \p Dirs,
/// the compiler's directory nor the system directory (not on PATH, not next to
/// \p Lib), else "".
static std::string missingDependency(StringRef Lib, StringRef LoadError,
                                     const std::vector<std::string> &Dirs) {
  auto Buf = llvm::MemoryBuffer::getFile(Lib, /*IsText=*/false,
                                         /*RequiresNullTerminator=*/false);
  if (!Buf)
    return "";
  StringRef Image = (*Buf)->getBuffer();
  if (!Image.starts_with("MZ")) {
    // glibc: "<needed>: cannot open shared object file: ...".
    StringRef Needed = LoadError.split(": cannot open").first;
    if (Needed != LoadError &&
        llvm::sys::path::filename(Needed) != llvm::sys::path::filename(Lib))
      return Needed.str();
    return "";
  }
  std::vector<std::string> Search(Dirs.begin(), Dirs.end());
  static int Anchor;
  Search.push_back(std::string(llvm::sys::path::parent_path(
      llvm::sys::fs::getMainExecutable("clang", &Anchor))));
  if (std::optional<std::string> Root =
          llvm::sys::Process::GetEnv("SystemRoot"))
    Search.push_back(*Root + "\\System32");
  for (const std::string &Dll : peImports(Image)) {
    StringRef D(Dll);
    // API sets are resolved by the loader itself.
    if (D.starts_with_insensitive("api-ms-") ||
        D.starts_with_insensitive("ext-ms-"))
      continue;
    bool Found = false;
    for (const std::string &Dir : Search) {
      SmallString<256> P(Dir);
      llvm::sys::path::append(P, D);
      if (llvm::sys::fs::exists(P)) {
        Found = true;
        break;
      }
    }
    if (!Found)
      return Dll;
  }
  return "";
}

/// The directories of -fnative-library-dir=, absolute, for loadNativeLibrary.
std::vector<std::string> SemaNative::libraryDirs() const {
  std::vector<std::string> Dirs;
  for (const std::string &D :
       S.getPreprocessor().getPreprocessorOpts().NativeLibraryDirs) {
    SmallString<256> P(absolutePath(D));
    llvm::sys::path::native(P);
    Dirs.push_back(std::string(P));
  }
  return Dirs;
}

void SemaNative::diagnoseLoadFailure(SourceLocation Loc, StringRef Lib,
                                     StringRef Err) {
  const PreprocessorOptions &PPOpts = S.getPreprocessor().getPreprocessorOpts();
  std::string Needed =
      missingDependency(absolutePath(Lib), Err, PPOpts.NativeLibraryDirs);
  if (Needed.empty())
    S.Diag(Loc, diag::err_native_load) << Lib << Err;
  else
    S.Diag(Loc, diag::err_native_load_needed) << Needed << Lib << Err;
}

bool SemaNative::loadLibrariesInHelper(SourceLocation Loc,
                                       ArrayRef<std::string> Given,
                                       ArrayRef<std::string> Copies) {
  for (size_t I = 0; I != Copies.size(); ++I) {
    uint32_t Handle;
    NativeHelper::Failure F;
    if (Helper->load(Copies[I], Handle, F))
      continue;
    // Named as given, as when loaded in this process.
    if (F.Kind == NativeHelper::Failure::Load && F.Library == Copies[I])
      diagnoseLoadFailure(Loc, Given[I], F.Message);
    else
      diagnoseHelperFailure(F, "", Loc);
    return false;
  }
  return true;
}

bool SemaNative::loadLibrariesInProcess(SourceLocation Loc,
                                        ArrayRef<std::string> Given,
                                        ArrayRef<std::string> Copies) {
  std::string Key = llvm::join(Copies, "\n");
  LoadedLibraries &LL = loadedLibraries();
  std::lock_guard<std::mutex> Lock(LL.M);
  // Another set no compilation holds is unloaded.
  for (auto It = LL.Sets.begin(); It != LL.Sets.end();) {
    if (It->first != Key && !It->second.Holders) {
      unload(It->second);
      It = LL.Sets.erase(It);
    } else {
      ++It;
    }
  }
  LoadedLibrarySet &Set = LL.Sets[Key];
  for (size_t I = Set.Libs.size(); I < Copies.size(); ++I) {
    std::string Err;
    llvm::sys::DynamicLibrary DL =
        loadNativeLibrary(Copies[I], libraryDirs(), &Err);
    quietNativeRuntimes();
    if (!DL.isValid()) {
      if (!Set.Holders) {
        unload(Set);
        LL.Sets.erase(Key);
      }
      diagnoseLoadFailure(Loc, Given[I], Err);
      return false;
    }
    Set.Libs.push_back(DL);
  }
  ++Set.Holders;
  HeldLibs = Key;
  return true;
}

bool SemaNative::loadLibraries(SourceLocation Loc) {
  LibState &State = Libs[isolated()];
  if (State != LibState::NotLoaded)
    return State == LibState::Loaded;
  State = LibState::Failed;
  auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
  // What is loaded is a copy of each library in the cache (loadCopy), by
  // its absolute path in the form of the host (the Windows loader takes
  // only backslashes): a library of the native code that needs it finds
  // the one loaded here.
  std::vector<std::string> Given = S.getLangOpts().NativeMacroLibs;
  std::vector<std::string> Copies;
  for (const std::string &L : Given) {
    SmallString<256> P(absolutePath(L));
    llvm::sys::path::native(P);
    std::string Err;
    std::string Copy = Cache->loadCopy(P, Err);
    if (Copy.empty()) {
      S.Diag(Loc, diag::err_native_load) << L << Err;
      return false;
    }
    Copies.push_back(Copy);
  }
  if (isolated() ? !loadLibrariesInHelper(Loc, Given, Copies)
                 : !loadLibrariesInProcess(Loc, Given, Copies))
    return false;
  LoadedLibs = std::move(Copies);
  State = LibState::Loaded;
  // The compile depends on the libraries it calls: a rebuilt library reruns
  // it (written to -MD as depends_on writes a file).
  for (const std::string &L : Given)
    dependsOn(absolutePath(L));
  return true;
}

/// The target the module files were built for, all the same, in \p Triple
/// ("" if none says); false (after an error unless \p Quiet) if they differ.
bool SemaNative::moduleFilesTarget(SourceLocation Loc, std::string &Triple,
                                   bool Quiet) {
  const PreprocessorOptions &PPOpts = S.getPreprocessor().getPreprocessorOpts();
  const auto &Builds = PPOpts.NativeModuleBuilds;
  for (size_t I = 0; I != Builds.size(); ++I) {
    if (Builds[I].Triple.empty())
      continue;
    if (Triple.empty()) {
      Triple = Builds[I].Triple;
    } else if (llvm::Triple(Triple) != llvm::Triple(Builds[I].Triple)) {
      if (!Quiet)
        S.Diag(Loc, diag::err_native_targets_differ)
            << PPOpts.NativeModuleFiles[0] << Triple
            << PPOpts.NativeModuleFiles[I] << Builds[I].Triple;
      return false;
    }
  }
  return true;
}

/// For the MSVC target: whether the module files use the debug DLL runtime
/// (/MDd rather than /MD), all the same; false (after an error unless
/// \p Quiet) if one uses the static runtime or they differ.
bool SemaNative::moduleFilesRuntime(SourceLocation Loc, bool &DebugRuntime,
                                    bool Quiet) {
  const PreprocessorOptions &PPOpts = S.getPreprocessor().getPreprocessorOpts();
  const auto &Builds = PPOpts.NativeModuleBuilds;
  std::optional<bool> Debug;
  for (size_t I = 0; I != Builds.size(); ++I) {
    if (Builds[I].Triple.empty())
      continue;
    if (!Builds[I].DLLRuntime) {
      if (Quiet)
        return false;
      S.Diag(Loc, diag::err_native_msvc_runtime)
          << 0 << PPOpts.NativeModuleFiles[I];
      S.Diag(Loc, diag::note_native_msvc_runtime) << 0;
      return false;
    }
    if (Debug && *Debug != Builds[I].DebugRuntime) {
      if (Quiet)
        return false;
      S.Diag(Loc, diag::err_native_msvc_runtime_mixed)
          << 0 << PPOpts.NativeModuleFiles[I] << Builds[I].DebugRuntime
          << *Debug;
      S.Diag(Loc, diag::note_native_msvc_runtime) << 1;
      return false;
    }
    Debug = Builds[I].DebugRuntime;
  }
  DebugRuntime = Debug.value_or(false);
  return true;
}

/// The target the native code is built for: one named in
/// -fnative-compile-arg= (\p Target stays empty: it is passed as given),
/// else the one the module files were built for, else the program's if it
/// runs on this machine, else the compiler's own (empty). The target itself
/// goes to \p Triple; for the MSVC target, the DLL runtime of the module
/// files to \p DebugRuntime.
bool SemaNative::nativeTarget(SourceLocation Loc, llvm::Triple &Triple,
                              std::string &Target, bool &DebugRuntime,
                              bool Quiet) {
  const PreprocessorOptions &PPOpts = S.getPreprocessor().getPreprocessorOpts();
  std::string Given = PPOpts.NativeTarget;
  // The last --target of the native compile options, as the driver takes it.
  if (Given.empty())
    forEachOption(PPOpts.NativeCompileArgs,
                  llvm::opt::Visibility(options::ClangOption),
                  [&](const llvm::opt::Arg &A, ArrayRef<std::string>) {
                    if (A.getOption().matches(options::OPT_target))
                      Given = A.getValue();
                  });
  std::string FromModules;
  if (!moduleFilesTarget(Loc, FromModules, Quiet))
    return false;
  if (!PPOpts.NativeTarget.empty())
    Target = PPOpts.NativeTarget; // -fnative-target= is not a compile arg
  else if (Given.empty())
    Target = FromModules;
  if (Given.empty() && Target.empty()) {
    const llvm::Triple &Program = S.Context.getTargetInfo().getTriple();
    llvm::Triple Host(llvm::sys::getProcessTriple());
    if (gcpp::sameMachine(Program, Host, /*Environment=*/false))
      Target = Program.str();
  }
  llvm::Triple T(Given.empty() ? Target : Given);
  if (T.getTriple().empty())
    T = llvm::Triple(llvm::sys::getDefaultTargetTriple());
  Triple = T;
  return !T.isWindowsMSVCEnvironment() ||
         moduleFilesRuntime(Loc, DebugRuntime, Quiet);
}

static std::string md5Hex(StringRef Data) {
  llvm::MD5 H;
  H.update(Data);
  llvm::MD5::MD5Result R;
  H.final(R);
  return std::string(R.digest());
}

bool SemaNative::nativeSettings(SourceLocation Loc,
                                NativeBuildCache::Settings &Set, bool Quiet) {
  const PreprocessorOptions &PPOpts = S.getPreprocessor().getPreprocessorOpts();
  Set = NativeBuildCache::settingsFor(PPOpts);
  Set.PassThrough = PPOpts.NativeCompileArgs;
  Set.Extra = PPOpts.NativeExtraArgs;
  llvm::Triple Native;
  if (!nativeTarget(Loc, Native, Set.Target, Set.DebugRuntime, Quiet))
    return false;
  // The program's other options (target, code generation, libraries,
  // toolchain) when the native code is built for the program's target.
  const llvm::Triple &Program = S.Context.getTargetInfo().getTriple();
  if (gcpp::sameMachine(Native, Program))
    llvm::append_range(Set.PassThrough, PPOpts.NativeProgramArgs);
  Set.WorkingDir = workingDir();
  return true;
}

bool SemaNative::makeCache(SourceLocation Loc, bool Quiet) {
  auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
  if (Cache)
    return true;
  const PreprocessorOptions &PPOpts = S.getPreprocessor().getPreprocessorOpts();
  {
    NativeBuildCache::Settings Set;
    if (!nativeSettings(Loc, Set, Quiet))
      return false;
    // Headers are found where the module files found theirs.
    std::vector<std::pair<std::string, std::string>> Headers;
    bool Libcxx = false;
    for (const auto &B : PPOpts.NativeModuleBuilds) {
      Libcxx |= B.Libcxx;
      for (const auto &H : B.HeaderOptions)
        if (!llvm::is_contained(Headers, H))
          Headers.push_back(H);
    }
    if (!Headers.empty()) {
      Set.CompileOptions.push_back("-nostdinc");
      for (const auto &[Opt, Value] : Headers) {
        Set.CompileOptions.push_back("-Xclang");
        Set.CompileOptions.push_back(Opt);
        if (!Value.empty()) {
          Set.CompileOptions.push_back("-Xclang");
          Set.CompileOptions.push_back(Value);
        }
      }
    }
    if (Libcxx)
      Set.PassThrough.push_back("-stdlib=libc++");
    // The module files are given per call (call()): each generated unit
    // reads only the native version of the module it calls into.
    // The generated unit is native code: the module files are native
    // versions, which it imports as the version of its own build.
    Set.CompileOptions.push_back("-Xclang");
    Set.CompileOptions.push_back("-fgcpp-native-build");
    // Only the compiler sees native versions: the generated unit imports
    // them with `native import`, which written code cannot.
    Set.CompileOptions.push_back("-Xclang");
    Set.CompileOptions.push_back("-fgcpp-generated-native-unit");
    Cache = std::make_unique<NativeBuildCache>(S.getDiagnostics(), Set);
  }
  return true;
}

/// The headers every generated translation unit includes first: the library
/// types that cross can be named there. The unit's text has it, and
/// its precompiled header is made of it: the guard keeps a unit compiled
/// with that header from defining __tin_type again (which failed every such
/// compile, and the unit was compiled again without the header).
static const char NativeUnitPrelude[] =
    "#ifndef __TIN_NATIVE_UNIT_PRELUDE\n#define __TIN_NATIVE_UNIT_PRELUDE\n"
    "#include <array>\n#include <deque>\n#include <expected>\n"
    "#include <forward_list>\n#include <list>\n#include <map>\n"
    "#include <optional>\n#include <set>\n#include <string>\n"
    "#include <tuple>\n#include <unordered_map>\n"
    "#include <unordered_set>\n#include <utility>\n#include <vector>\n"
    "#include <meta>\n"
    // How a type template argument is written in __builtin_ti_native_ref(2).
    "template <class> struct __tin_type {};\n#endif\n";

/// After the imports of a generated unit: the crossing types every unit
/// with these imports has (crossingTypes).
static const char CrossingSnapshotLine[] =
    "static_assert(__builtin_ti_native_ref(5) == 0);\n";

void SemaNative::prepare() {
  // The precompiled header of what every generated unit includes is built
  // while the translation unit is parsed, if it is not in the cache yet.
  // Once: a cache made already is preparing, or building for a call.
  if (Cache)
    return;
  const PreprocessorOptions &PPOpts = S.getPreprocessor().getPreprocessorOpts();
  if (PPOpts.NativeModuleFiles.empty() || PPOpts.NativeCalls == "none" ||
      !makeCache(SourceLocation(), /*Quiet=*/true))
    return;
  auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
  Cache->prepare(NativeUnitPrelude);
}

/// \p S as a string literal (octal escapes: no escape runs into the next
/// character).
static std::string quoteBytes(StringRef S) {
  std::string R = "\"";
  for (unsigned char C : S) {
    if (isalnum(C) || C == ' ' || C == '_') {
      R += char(C);
      continue;
    }
    char Buf[5];
    snprintf(Buf, sizeof Buf, "\\%03o", C);
    R += Buf;
  }
  return R + "\"";
}

std::string SemaNative::workingDir() const {
  FileManager &FM = S.getSourceManager().getFileManager();
  SmallString<256> Dir(FM.getFileSystemOpts().WorkingDir);
  if (Dir.empty()) {
    if (llvm::ErrorOr<std::string> CWD =
            FM.getVirtualFileSystem().getCurrentWorkingDirectory())
      Dir = *CWD;
  }
  if (!Dir.empty())
    llvm::sys::fs::make_absolute(Dir);
  return std::string(Dir);
}

std::string SemaNative::absolutePath(StringRef Path) const {
  SmallString<256> P(Path);
  std::string Dir = workingDir();
  if (Dir.empty())
    llvm::sys::fs::make_absolute(P);
  else
    llvm::sys::path::make_absolute(Dir, P);
  return std::string(P);
}

void SemaNative::diagnoseHelperFailure(const NativeHelper::Failure &F,
                                       StringRef Name, SourceLocation Loc) {
  switch (F.Kind) {
  case NativeHelper::Failure::Load:
    S.Diag(Loc, diag::err_native_load) << F.Library << F.Message;
    return;
  case NativeHelper::Failure::Crashed:
    S.Diag(Loc, diag::err_native_helper) << 0 << Name;
    return;
  case NativeHelper::Failure::Interrupted:
    S.Diag(Loc, diag::err_native_helper) << 2 << Name;
    return;
  case NativeHelper::Failure::Other:
    S.Diag(Loc, diag::err_native_helper) << 1 << F.Message;
    return;
  }
}

bool SemaNative::isolated() const { return CallIsolated && Helper; }

bool SemaNative::addPolicy(StringRef Owner, PolicyRequest R) {
  auto [It, New] = Policies.try_emplace(Owner, R);
  if (New || It->second.Policy == R.Policy)
    return true;
  S.Diag(R.Loc, diag::err_native_policy_conflict)
      << Owner << It->second.Policy << R.Policy;
  S.Diag(It->second.Loc, diag::note_native_policy_requested)
      << It->second.Policy;
  return false;
}

void SemaNative::requestPolicy(unsigned Policy, SourceLocation Loc) {
  const Module *M = S.getCurrentModule();
  if (!M || !M->isModuleInterfaceUnit()) {
    S.Diag(Loc, diag::err_native_policy_outside_interface);
    return;
  }
  // A module without native code (declared without `native`): the request
  // has no effect. A partition does not know about its module.
  if (!M->getVersionWords().hasNative() && !M->isModulePartition())
    S.Diag(Loc, diag::warn_native_policy_unused)
        << M->getPrimaryModuleInterfaceName();
  if (addPolicy(M->getPrimaryModuleInterfaceName(), {Policy, Loc}) &&
      !OwnPolicy)
    OwnPolicy = PolicyRequest{Policy, Loc};
}

void SemaNative::importPolicy(StringRef Module, unsigned Policy,
                              SourceLocation Loc) {
  addPolicy(Module.split(':').first, {Policy, Loc});
}

void SemaNative::diagnoseNotRun() {
  if (NotRunLoc.isInvalid())
    return;
  S.Diag(NotRunLoc, diag::remark_native_calls_not_run)
      << (S.getPreprocessor().getPreprocessorOpts().NativeCalls == "isolated");
  NotRunLoc = SourceLocation();
}

bool SemaNative::call(const FunctionDecl *FD, StringRef In, std::string &Out,
                      SourceLocation Loc, InjectionSource Source,
                      const FunctionDecl *Caller) {
  unsigned Errors = S.getDiagnostics().getNumErrors();
  llvm::SaveAndRestore SaveCaller(CallCaller, Caller);
  if (diagnoseOutOfDate(FD, Loc))
    return false;
  if (runCall(FD, In, Out, Loc, Source))
    return true;
  if (S.getDiagnostics().getNumErrors() != Errors)
    noteOutOfDate(FD, Loc);
  return false;
}

bool SemaNative::diagnoseOutOfDate(const FunctionDecl *FD, SourceLocation Loc) {
  const Module *M = FD ? FD->getOwningModule() : nullptr;
  if (!M || !M->isNamedModule())
    return false;
  std::string Owner = M->getPrimaryModuleInterfaceName().str();
  const PreprocessorOptions &PPOpts = S.getPreprocessor().getPreprocessorOpts();
  // Why, each said in a note: a native module file of the module older than
  // one of its inputs, a library that is not there.
  SmallVector<size_t, 2> Older;
  for (size_t I = 0; I != PPOpts.NativeModuleNames.size(); ++I) {
    StringRef N = PPOpts.NativeModuleNames[I];
    if ((N == Owner || N.starts_with(Owner + ":")) &&
        I < PPOpts.NativeModuleBuilds.size() &&
        !PPOpts.NativeModuleBuilds[I].ChangedInput.empty())
      Older.push_back(I);
  }
  SmallVector<StringRef, 2> Missing;
  auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
  for (const std::string &L : S.getLangOpts().NativeMacroLibs)
    if (!llvm::sys::fs::exists(absolutePath(L)))
      Missing.push_back(L);
  if (Older.empty() && Missing.empty())
    return false;
  S.Diag(Loc, diag::err_native_library_out_of_date) << Owner;
  for (size_t I : Older)
    S.Diag(Loc, diag::note_native_module_out_of_date)
        << PPOpts.NativeModuleFiles[I]
        << PPOpts.NativeModuleBuilds[I].ChangedInput;
  for (StringRef L : Missing)
    S.Diag(Loc, diag::note_native_library_missing) << L;
  return true;
}

void SemaNative::noteOutOfDate(const FunctionDecl *FD, SourceLocation Loc) {
  // A failed call says what of the native side the build has not made
  // (again) yet: an editor (clangd) sees the program's sources as they are,
  // the native side as last built. Each once.
  const PreprocessorOptions &PPOpts = S.getPreprocessor().getPreprocessorOpts();
  for (size_t I = 0; I != PPOpts.NativeModuleFiles.size(); ++I)
    if (I < PPOpts.NativeModuleBuilds.size() &&
        !PPOpts.NativeModuleBuilds[I].ChangedInput.empty() &&
        NotedOutOfDate.insert(PPOpts.NativeModuleFiles[I]).second)
      S.Diag(Loc, diag::note_native_module_out_of_date)
          << PPOpts.NativeModuleFiles[I]
          << PPOpts.NativeModuleBuilds[I].ChangedInput;
  const Module *M = FD ? FD->getOwningModule() : nullptr;
  if (!M || !M->isNamedModule())
    return;
  std::string Owner = M->getPrimaryModuleInterfaceName().str();
  // A file that cannot be read ("": reported already) may be the one.
  bool Given = llvm::any_of(PPOpts.NativeModuleNames, [&](StringRef N) {
    return N.empty() || N == Owner || N.starts_with(Owner + ":");
  });
  if (!Given && NotedOutOfDate.insert(":" + Owner).second)
    S.Diag(Loc, diag::note_native_module_none) << Owner;
}

/// Bytes 0-7 of \p Bytes (as many as there are) as a little-endian number.
static uint64_t readU64(StringRef Bytes) {
  uint64_t V = 0;
  for (size_t I = 0; I < 8 && I < Bytes.size(); ++I)
    V |= uint64_t((unsigned char)Bytes[I]) << (8 * I);
  return V;
}

/// The start of the entry of a generated unit, up to its body.
static const char EntryHead[] =
    "#ifdef _WIN32\n__declspec(dllexport)\n#endif\n"
    "extern \"C\" int __tin_native_entry(const char *__input, unsigned long "
    "long __n, char **__output, unsigned long long *__outn) {\n";

/// After the entry: the function that frees the result buffer.
static const char EntryTail[] =
    "#ifdef _WIN32\n__declspec(dllexport)\n#endif\n"
    "extern \"C\" void __tin_native_free(char *__p) "
    "{ ::std::meta::__native_free(__p); }\n";

/// The shared catch unit of a set of imports: the catch of the exceptions of
/// the types every unit with these imports has (the snapshot), compiled once
/// for them and linked into each unit.
static const char SharedCatch[] =
    "bool ::std::meta::__native_shared_catch(const ::std::exception_ptr "
    "&__e, ::std::string &__res) {\n"
    "  return ::std::meta::__native_catch(__e, __res, "
    "__builtin_ti_native_ref(4, (int *)nullptr, 2), "
    "::std::meta::__native_basic_types{}, "
    "::std::meta::__native_types<>{});\n}\n";

/// One native call: the generated translation units it needs, built, loaded
/// and run. The unit whose entry calls the function, linked with the shared
/// catch unit of its imports; when the function throws an exception of a
/// type that unit does not catch, a unit that catches it.
class SemaNative::CallUnit {
public:
  CallUnit(SemaNative &N, const FunctionDecl *FD, SourceLocation Loc)
      : N(N), S(N.S), FD(FD), Loc(Loc),
        PPOpts(N.S.getPreprocessor().getPreprocessorOpts()) {}

  /// -fnative-calls= for this call: "none" runs no call, "isolated" runs it
  /// in the helper (clang-native-helper next to this program). The module of
  /// the function may ask where its calls run: from in-process to isolated
  /// always, to in-process under "isolated" with
  /// -fnative-calls-override=permissive.
  StringRef mode() {
    StringRef Mode = PPOpts.NativeCalls;
    const Module *M = FD ? FD->getOwningModule() : nullptr;
    if (Mode == "none" || !M || !M->isNamedModule())
      return Mode;
    StringRef Owner = M->getPrimaryModuleInterfaceName();
    auto It = N.Policies.find(Owner);
    if (It == N.Policies.end())
      return Mode;
    if (It->second.Policy == 1)
      return "isolated";
    if (Mode == "isolated" && PPOpts.NativeCallsOverride == "permissive")
      return "in-process";
    if (Mode == "isolated" && N.NotGranted.insert(Owner).second)
      S.Diag(Loc, diag::warn_native_policy_not_granted) << Owner;
    return Mode;
  }

  /// Whether the call runs under \p Mode. "isolated" without the helper is an
  /// error, unless the helper is optional (clangd's default): then, as under
  /// "none", the evaluation fails (note_ti_native_call_failed, by which tools
  /// leave out what depends on it) and diagnoseNotRun says why.
  bool mayRun(StringRef Mode) {
    if (Mode == "isolated" && !N.Helper) {
      std::string Program = NativeHelper::find();
      if (!Program.empty()) {
        // The library directories are made absolute against the working
        // directory, which is read from the file system.
        auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
        N.Helper = std::make_unique<NativeHelper>(Program, N.libraryDirs());
      } else if (!PPOpts.NativeHelperOptional) {
        if (!N.HelperMissing)
          S.Diag(Loc, diag::err_native_helper_missing) << NativeHelper::path();
        N.HelperMissing = true;
        return false;
      }
    }
    if (Mode == "none" || (Mode == "isolated" && !N.Helper)) {
      if (N.NotRunLoc.isInvalid())
        N.NotRunLoc = Loc;
      return false;
    }
    return true;
  }

  /// Makes the text of the units; \p Values: the values of the template
  /// arguments. False after an error.
  bool build(StringRef Values) {
    Name = knownName(FD);
    if (PPOpts.NativeModuleFiles.empty() &&
        S.getLangOpts().NativeMacroLibs.empty()) {
      S.Diag(Loc, diag::err_native_no_code) << Name;
      return false;
    }
    std::string Lines = "// Generated by clang: native compile-time code.\n";
    std::string Imports;
    if (!addModuleFiles(owner(), Lines, Imports))
      return false;
    std::string Signature = signature();
    if (!addTemplateArguments(Values))
      return false;
    // The library types that cross can be named after the prelude.
    Head = Lines + NativeUnitPrelude + Imports + CrossingSnapshotLine;
    SharedText = Head + SharedCatch;
    Text = entryText(Signature);
    return true;
  }

  /// Runs the call with the arguments \p In; \p Out: the result, as
  /// __native_call reads it.
  bool run(StringRef In, std::string &Out) {
    // An error on the line of a type argument: the native code has no type
    // of that name.
    auto OnCompileError = [&](unsigned Line) {
      if (Line < FirstTypeLine || Line >= FirstTypeLine + TypeArgs.size())
        return false;
      S.Diag(Loc, diag::err_native_no_type_arg)
          << TypeArgs[Line - FirstTypeLine].Shown << Name;
      return true;
    };
    Entry E = load(Text, OnCompileError);
    if (!E.valid())
      return false;
    int Status = 0;
    if (!runEntry(E, In, Status, Out))
      return false;
    if (Status == 2 && Out.size() > 8 && !catchPending(Status, Out))
      return false;
    return result(Status, Out);
  }

private:
  SemaNative &N;
  Sema &S;
  const FunctionDecl *FD;
  SourceLocation Loc;
  const PreprocessorOptions &PPOpts;
  /// The name the function is known under in native code.
  std::string Name;
  /// What every unit of the call begins with: its module files, the
  /// prelude, its imports and the crossing snapshot.
  std::string Head;
  /// The unit whose entry calls the function, and the shared catch unit.
  std::string Text, SharedText;
  /// A type argument: as the native code spells it, and as an error shows
  /// it. Each is named on a line of its own in the unit (__tin_targN), the
  /// first at FirstTypeLine, so that a type the native code does not have is
  /// reported by its name.
  struct TypeArgument {
    std::string Spelling, Shown;
  };
  std::vector<TypeArgument> TypeArgs;
  unsigned FirstTypeLine = 0;
  /// The template arguments, as the entry passes them on.
  std::string TemplateArgText;
  /// The values of the template arguments, and as a string literal.
  StringRef CallValues;
  std::string CallValuesLiteral;
  unsigned ValueIndex = 0;

  /// The module whose native version the units import: the one the function
  /// belongs to; for a function declared outside any module, the one whose
  /// native version has a native implementation known under its name. ""
  /// for none.
  std::string owner() const {
    if (const Module *M = FD->getOwningModule())
      if (M->isNamedModule())
        return M->getPrimaryModuleInterfaceName().str();
    StringRef Wanted = StringRef(Name).ltrim(':');
    for (size_t I = 0; I != PPOpts.NativeModuleBuilds.size() &&
                       I != PPOpts.NativeModuleNames.size();
         ++I)
      for (const std::string &Impl :
           PPOpts.NativeModuleBuilds[I].Implementations)
        if (StringRef(Impl).ltrim(':') == Wanted)
          return StringRef(PPOpts.NativeModuleNames[I]).split(':').first.str();
    return "";
  }

  /// Adds the module file lines of the units to \p Lines (getEntry gives a
  /// unit exactly the files named there) and their imports to \p Imports.
  /// The units import the native version of \p Owner (with its partitions)
  /// and no other: the native versions of other modules may import target
  /// versions of the same names, and no unit sees both versions of a module.
  /// Without such a module (or a module file of it), every module file given.
  bool addModuleFiles(const std::string &Owner, std::string &Lines,
                      std::string &Imports) {
    auto OwnedBy = [&](StringRef M) {
      return M == Owner || M.starts_with(Owner + ":");
    };
    bool AnyOwned = !Owner.empty() && llvm::any_of(PPOpts.NativeModuleNames,
                                                   [&](const std::string &M) {
                                                     return OwnedBy(M);
                                                   });
    for (size_t I = 0; I != PPOpts.NativeModuleFiles.size(); ++I) {
      if (AnyOwned && !OwnedBy(PPOpts.NativeModuleNames[I]))
        continue;
      if (!checkModuleFile(I))
        return false;
      const std::string &F = PPOpts.NativeModuleFiles[I];
      const std::string &Hash = moduleFileHash(F);
      std::string Abs;
      {
        auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
        Abs = N.absolutePath(F);
      }
      const std::string &ModuleName = PPOpts.NativeModuleNames[I];
      Lines += "// module file " + ModuleName + "=" + Abs + " " + Hash + "\n";
      // A partition is not imported: its primary interface brings in what it
      // exports, and the file is still given (-fmodule-file=a:p=...). A
      // native version is imported with `native import`, an ordinary module
      // compiled for the native machine with `import`.
      if (!StringRef(ModuleName).contains(':'))
        Imports += (I < PPOpts.NativeModuleBuilds.size() &&
                            PPOpts.NativeModuleBuilds[I].NativeVersion
                        ? "native import "
                        : "import ") +
                   ModuleName + ";\n";
    }
    return true;
  }

  /// Whether the native module file \p I can be imported: it has a module
  /// name (it was not made by another version of the compiler), and native
  /// code is compiled in the program's language mode: a file of another is
  /// refused, as the compiler refuses any module file of another mode, here
  /// with both modes named.
  bool checkModuleFile(size_t I) {
    const std::string &F = PPOpts.NativeModuleFiles[I];
    const auto *Build = I < PPOpts.NativeModuleBuilds.size()
                            ? &PPOpts.NativeModuleBuilds[I]
                            : nullptr;
    if (I >= PPOpts.NativeModuleNames.size() ||
        PPOpts.NativeModuleNames[I].empty()) {
      StringRef Version = Build ? StringRef(Build->CompilerVersion) : "";
      if (!Version.empty() && Version != getClangFullRepositoryVersion())
        S.Diag(Loc, diag::err_native_module_version)
            << F << Version << getClangFullRepositoryVersion();
      else
        S.Diag(Loc, diag::err_native_module_name) << F;
      return false;
    }
    if (!Build || Build->LangStandard.empty() ||
        S.getLangOpts().LangStd == LangStandard::lang_unspecified)
      return true;
    StringRef Own =
        LangStandard::getLangStandardForKind(S.getLangOpts().LangStd).getName();
    if (Build->LangStandard == Own)
      return true;
    S.Diag(Loc, diag::err_native_module_standard)
        << F << Build->LangStandard << Own;
    return false;
  }

  /// The MD5 of the module file \p F, part of the cache key: read once in a
  /// translation unit; "" if it cannot be read.
  const std::string &moduleFileHash(const std::string &F) {
    auto [It, New] = N.ModuleFileHashes.try_emplace(F);
    if (!New)
      return It->second;
    auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
    // Read, not mapped: Windows cannot replace a mapped file, and the build
    // rewrites module files while an editor's clangd compiles. (A file is
    // read rather than mapped only with a null terminator.)
    if (auto Buf = llvm::MemoryBuffer::getFile(N.absolutePath(F),
                                               /*IsText=*/false,
                                               /*RequiresNullTerminator=*/true,
                                               /*IsVolatile=*/true))
      It->second = md5Hex((*Buf)->getBuffer());
    return It->second;
  }

  /// The type the native function is matched with: each parameter as the
  /// native code has it (translate_wire); the result too (only
  /// std::meta::info has another type there, native::info).
  std::string signature() {
    const auto *Proto = FD->getType()->castAs<FunctionProtoType>();
    std::string Sig = N.nativeSpelling(Proto->getReturnType(), Loc) + " (*)(";
    for (unsigned I = 0, E = Proto->getNumParams(); I != E; ++I)
      Sig += (I ? ", " : "") + N.nativeSpelling(Proto->getParamType(I), Loc);
    return Sig + ")";
  }

  /// Passes along the template arguments, all of them: a type or a template
  /// by its name, a value sent like a function argument (rebuilt in the unit
  /// with wire<T>::from from \p Values). A pointer or a reference does not
  /// cross: an error.
  bool addTemplateArguments(StringRef Values) {
    const TemplateArgumentList *TAL = FD->getTemplateSpecializationArgs();
    if (!TAL)
      return true;
    CallValues = Values;
    CallValuesLiteral = quoteBytes(Values);
    QualType Bad;
    for (const TemplateArgument &A : TAL->asArray()) {
      if (addTemplateArgument(A, Bad))
        continue;
      S.Diag(Loc, diag::err_native_targ) << Name << Bad;
      S.Diag(Loc, diag::note_native_targ) << Bad
                                          << (Bad->isPointerType()     ? 0
                                              : Bad->isReferenceType() ? 1
                                                                       : 2);
      return false;
    }
    return true;
  }

  /// One template argument (each element of a pack); false with \p Bad, its
  /// type, if it does not cross.
  bool addTemplateArgument(const TemplateArgument &A, QualType &Bad) {
    switch (A.getKind()) {
    case TemplateArgument::Pack:
      for (const TemplateArgument &E : A.pack_elements())
        if (!addTemplateArgument(E, Bad))
          return false;
      return true;
    case TemplateArgument::Type:
      // A type argument is passed as what the native code has for it.
      TemplateArgText +=
          ", ::__tin_type<__tin_targ" + std::to_string(TypeArgs.size()) + ">{}";
      TypeArgs.push_back(
          {N.nativeSpelling(A.getAsType(), Loc), N.printType(A.getAsType())});
      return true;
    case TemplateArgument::Integral:
      addValue(A.getIntegralType());
      return true;
    case TemplateArgument::StructuralValue:
      addValue(A.getStructuralValueType());
      return true;
    case TemplateArgument::Declaration: {
      // A value of class type is a template parameter object; a pointer or a
      // reference does not cross.
      QualType T = A.getParamTypeForDecl();
      if (isa<TemplateParamObjectDecl>(A.getAsDecl()) &&
          !T->isReferenceType() && !T->isPointerType()) {
        addValue(T.getUnqualifiedType());
        return true;
      }
      Bad = T;
      return false;
    }
    case TemplateArgument::Template:
      TemplateArgText +=
          ", \"" + nativeQualifiedName(A.getAsTemplate().getAsTemplateDecl()) +
          "\"";
      return true;
    default:
      // A null pointer: it does not cross.
      Bad = A.getNonTypeTemplateArgumentType();
      return false;
    }
  }

  /// The next value of CallValues, of type \p T.
  void addValue(QualType T) {
    TemplateArgText += ", ::std::meta::__native_value<" + N.printType(T) +
                       ">(" + CallValuesLiteral + ", " +
                       std::to_string(CallValues.size()) + ", " +
                       std::to_string(ValueIndex++) + ")";
  }

  /// The unit whose entry calls the function (\p Signature: its type).
  std::string entryText(StringRef Signature) {
    std::string T = Head;
    FirstTypeLine = llvm::count(T, '\n') + 1;
    for (size_t I = 0; I != TypeArgs.size(); ++I)
      T += "using __tin_targ" + std::to_string(I) + " = " +
           TypeArgs[I].Spelling + ";\n";
    std::string Quoted;
    for (char C : Name)
      if (C != '"' && C != '\\')
        Quoted += C;
    return T + EntryHead +
           "  return ::std::meta::__native_thunk(__builtin_ti_native_ref(" +
           (FD->getTemplateSpecializationArgs() ? "2" : "1") + ", \"" + Quoted +
           "\", static_cast<" + Signature.str() + ">(nullptr)" +
           TemplateArgText + "), __input, __n, __output, __outn);\n}\n" +
           EntryTail;
  }

  /// The entry of the unit \p UnitText (linked with SharedText), built and
  /// loaded once in a compilation; invalid after an error. \p OnCompileError
  /// may report an error on a line of the unit.
  Entry load(const std::string &UnitText,
             std::function<bool(unsigned)> OnCompileError) {
    ConstevalProfiler::NativeScope Profile(
        S.getASTContext(), ConstevalProfiler::EntryKind::NativeLoad, FD);
    N.UsedNative = true;
    // An isolated call and one in this process have entries of their own.
    std::string Key = (N.isolated() ? "isolated\n" : "\n") + UnitText;
    auto It = N.Entries.find(Key);
    if (It != N.Entries.end())
      return It->second;
    // Building and loading the native code reads and writes files.
    auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
    if (!N.makeCache(Loc, /*Quiet=*/false) || !N.loadLibraries(Loc))
      return {};
    std::string Lib = buildLibrary(UnitText, std::move(OnCompileError));
    if (Lib.empty())
      return {};
    llvm::TimeTraceScope Trace("NativeLoad");
    Entry E = N.isolated() ? loadInHelper(Lib) : loadInProcess(Lib);
    if (E.valid())
      N.Entries[Key] = E;
    return E;
  }

  /// The library of the unit \p UnitText and the shared catch unit, built in
  /// the cache; "" after an error.
  std::string buildLibrary(const std::string &UnitText,
                           std::function<bool(unsigned)> OnCompileError) {
    NativeBuildCache &Cache = *N.Cache;
    NativeBuildCache::Source Src{Name, UnitText, std::move(OnCompileError)};
    Src.Generated = true;
    Src.Prelude = NativeUnitPrelude;
    NativeBuildCache::Source Shared{Name, SharedText, nullptr};
    Shared.Generated = true;
    Shared.Prelude = NativeUnitPrelude;
    // The module files the text names (addModuleFiles).
    std::string ModuleOptions;
    for (StringRef Line : llvm::split(StringRef(UnitText), '\n'))
      if (Line.consume_front("// module file "))
        ModuleOptions +=
            "'-fmodule-file=" + Line.rsplit(' ').first.str() + "' ";
    NativeBuildCache::Source Sources[] = {std::move(Src), std::move(Shared)};
    std::vector<NativeBuildCache::Object> Objects;
    if (!Cache.buildObjects(Loc, Sources, ModuleOptions, Objects) ||
        Objects.size() != 2 || Objects[0].Key.empty() || Objects[1].Key.empty())
      return "";
    // On ELF hosts a minimal link: the libraries it needs are loaded already
    // (loadLibraries), and its undefined symbols are theirs.
    std::string LinkOptions;
    bool Minimal = Cache.minimalLinks();
    for (const std::string &L : N.LoadedLibs) {
      if (Minimal)
        break;
      std::string O = Cache.linkOptionsFor(Loc, L);
      if (O.empty())
        return "";
      LinkOptions += O;
    }
    return Cache.buildLibrary(Loc, Objects, LinkOptions, Minimal);
  }

  Entry loadInHelper(const std::string &Lib) {
    Entry E;
    uint32_t Handle;
    NativeHelper::Failure F;
    if (!N.Helper->load(Lib, Handle, F)) {
      N.diagnoseHelperFailure(F, Name, Loc);
      return {};
    }
    E.Handle = Handle;
    return E;
  }

  Entry loadInProcess(const std::string &Lib) {
    std::string Err;
    llvm::sys::DynamicLibrary DL =
        loadNativeLibrary(Lib, N.libraryDirs(), &Err);
    quietNativeRuntimes();
    if (!DL.isValid()) {
      S.Diag(Loc, diag::err_native_load) << Lib << Err;
      return {};
    }
    {
      // Unloaded with the user's libraries it is linked with.
      LoadedLibraries &LL = loadedLibraries();
      std::lock_guard<std::mutex> Lock(LL.M);
      LL.Sets[*N.HeldLibs].Generated.push_back(DL);
    }
    Entry E;
    E.Call =
        reinterpret_cast<EntryFn>(DL.getAddressOfSymbol("__tin_native_entry"));
    E.Free =
        reinterpret_cast<FreeFn>(DL.getAddressOfSymbol("__tin_native_free"));
    if (!E.Call || !E.Free) {
      S.Diag(Loc, diag::err_native_entry)
          << Lib << (E.Call ? "__tin_native_free" : "__tin_native_entry");
      return {};
    }
    return E;
  }

  /// Runs the entry \p E with the input \p In: \p Status and \p Out are what
  /// it gives.
  bool runEntry(const Entry &E, StringRef In, int &Status, std::string &Out) {
    ++CallsRun;
    ConstevalProfiler::NativeScope Profile(
        S.getASTContext(), ConstevalProfiler::EntryKind::Native, FD);
    Out.clear();
    if (E.Handle)
      return runInHelper(*E.Handle, In, Status, Out);
    return runInProcess(E, In, Status, Out);
  }

  bool runInHelper(uint32_t Handle, StringRef In, int &Status,
                   std::string &Out) {
    NativeHelper::Failure F;
    auto Ask = [&](StringRef Query, std::string &Answer) {
      return N.answerQuery(Query, Answer);
    };
    if (N.Helper->call(Handle, In, Status, Out, F, Ask))
      return true;
    N.diagnoseHelperFailure(F, Name, Loc);
    return false;
  }

  bool runInProcess(const Entry &E, StringRef In, int &Status,
                    std::string &Out) {
    char *Buf = nullptr;
    unsigned long long Size = 0;
    installInProcessHost();
    SemaNative *Prev = exchangeActive(&N);
    unsigned long Exception = 0;
    std::optional<RunningCall> Outer =
        std::exchange(N.Running, RunningCall{Name, Loc});
    {
      native::CallStateScope State;
      Status = native::callGuarded(E.Call, In.data(), In.size(), &Buf, &Size,
                                   Exception);
    }
    N.Running = std::move(Outer);
    exchangeActive(Prev);
    if (Exception) {
      std::string Code;
      llvm::raw_string_ostream(Code) << llvm::format_hex(Exception, 10);
      S.Diag(Loc, diag::err_native_crashed) << Name << Code;
      return false;
    }
    if (Buf) {
      Out.assign(Buf, Size);
      E.Free(Buf);
    }
    return true;
  }

  /// An exception of a type the unit does not catch: the native code keeps
  /// it (\p Out: its address and the runtime's spelling of its type), and a
  /// unit of its own names the type and catches it; an exception crosses if
  /// its type does. The function ran once.
  bool catchPending(int &Status, std::string &Out) {
    std::string Address = Out.substr(0, 8), Thrown = Out.substr(8);
    unsigned ThrownLine = llvm::count(Head, '\n') + 1;
    std::string CatchText =
        Head + "using __tin_thrown = " + Thrown + ";\n" + EntryHead +
        "  return ::std::meta::__native_catch_pending<"
        "::std::meta::__native_types<__tin_thrown>>(__input, __n, __output, "
        "__outn);\n}\n" +
        EntryTail;
    // A thrown type the native code cannot name does not cross.
    auto OnCatchError = [&](unsigned Line) {
      if (Line != ThrownLine)
        return false;
      S.Diag(Loc, diag::err_native_exception) << Name << 1 << Thrown;
      return true;
    };
    Entry C = load(CatchText, OnCatchError);
    return C.valid() && runEntry(C, Address, Status, Out);
  }

  /// The result of the call by its status, as __native_call reads it.
  bool result(int Status, std::string &Out) {
    switch (Status) {
    case 0:
      // A value ('v'), or an exception that crosses ('x': its type's name and
      // its value), thrown at the call.
      Out.insert(0, 1, 'v');
      return true;
    case 3:
      Out.insert(0, 1, 'x');
      return true;
    case 5: {
      // A std::meta::native::exception: the 8-byte handle of where() and the
      // message; thrown at the call as a std::meta::exception ('n').
      uint64_t H = readU64(Out);
      if (const APValue *W = H ? N.reflectionOf(H) : nullptr)
        N.LastWhere = *W;
      Out = "n" + (Out.size() > 8 ? Out.substr(8) : std::string());
      return true;
    }
    case 1: {
      // A std::meta::bad_wire in the native code (__native_thunk): 'a'
      // (reading an argument), 'r' (writing the result), 'x' (writing an
      // exception) or '-', the type, its what().
      SmallVector<StringRef, 3> Parts;
      StringRef(Out).split(Parts, '\x1f', 2);
      Parts.resize(3);
      unsigned Which = Parts[0] == "a"   ? 0
                       : Parts[0] == "r" ? 1
                       : Parts[0] == "x" ? 2
                                         : 3;
      S.Diag(Loc, diag::err_native_wire) << Which << Parts[1] << Name;
      S.Diag(Loc, diag::note_native_wire) << Which << Parts[1] << Parts[2];
      return false;
    }
    default:
      S.Diag(Loc, diag::err_native_exception) << Name << 0 << "";
      return false;
    }
  }
};

bool SemaNative::runCall(const FunctionDecl *FD, StringRef In, std::string &Out,
                         SourceLocation Loc, InjectionSource Source) {
  CallUnit Unit(*this, FD, Loc);
  StringRef Mode = Unit.mode();
  llvm::SaveAndRestore KeepMode(CallIsolated, Mode == "isolated");
  if (!Unit.mayRun(Mode))
    return false;
  // The input: the 8-byte length of the values of the template arguments,
  // those values, the arguments (std::meta::__native_call).
  uint64_t Len = readU64(In);
  if (In.size() < 8 + Len) {
    S.Diag(Loc, diag::err_native_ref_misuse) << "malformed native call";
    return false;
  }
  if (!Unit.build(In.substr(8, Len)))
    return false;
  // The reflections native code obtains during the call: the handles of the
  // arguments were made while they were sent.
  beginCallFrame();
  Frames.back().Loc = Loc;
  Frames.back().Source = Source;
  LastWhere = APValue();
  llvm::scope_exit EndFrame([&] { endCallFrame(); });
  return Unit.run(In.substr(8 + Len), Out);
}
