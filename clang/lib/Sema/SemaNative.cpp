//===--- SemaNative.cpp - Native compile-time code -------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Native compile-time code (recon/spec/behavior.md ch. 4; SemaNative.h).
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
#include "clang/Sema/NativeHelper.h"
#include "clang/Sema/NativeCallState.h"
#include "clang/Sema/NativeLoad.h"
#include "clang/Sema/NativeQuiet.h"
#include "clang/Sema/Sema.h"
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
#include "llvm/Support/TimeProfiler.h"
#include "llvm/Support/VirtualFileSystem.h"
#include "llvm/TargetParser/Host.h"
#include "llvm/Support/SaveAndRestore.h"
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

void SemaNative::importKeptEnumerator(GlobalDeclID Pattern,
                                      GlobalDeclID Inst) {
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
    // Spec 3a.2: a part of a template that names it is read late.
    if (IdentifierInfo *II = FD->getIdentifier())
      II->setIsTINativeFunction();
  }
  return true;
}

std::string SemaNative::knownName(const FunctionDecl *FD) {
  if (const FunctionDecl *P = FD->getTemplateInstantiationPattern())
    FD = P;
  for (const FunctionDecl *R : FD->redecls())
    if (const auto *A = R->getAttr<TINativeAttr>())
      if (!A->getName().empty())
        return A->getName().str();
  PrintingPolicy P(FD->getASTContext().getLangOpts());
  P.SuppressInlineNamespace =
      llvm::to_underlying(PrintingPolicy::SuppressInlineNamespaceMode::All);
  P.SuppressUnwrittenScope = true;
  std::string N;
  llvm::raw_string_ostream OS(N);
  FD->printQualifiedName(OS, P);
  return N;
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
  R.setAllowHidden(true);
  if (!Meta || !S.LookupQualifiedName(R, Meta) || R.empty()) {
    S.Diag(Loc, diag::err_native_ref_misuse)
        << "std::meta::__native_call is not declared (include <meta>)";
    return ExprError();
  }
  QualType RetTy = FD->getReturnType();
  TemplateArgumentListInfo TArgs(Loc, Loc);
  TArgs.addArgument(TemplateArgumentLoc(
      TemplateArgument(RetTy), S.Context.getTrivialTypeSourceInfo(RetTy, Loc)));
  // The parameter types as declared, up to a pack (deduced): a reference
  // stays a reference, sent with wire<R> (4.2).
  for (QualType PT :
       FD->getType()->castAs<FunctionProtoType>()->getParamTypes()) {
    if (isa<PackExpansionType>(PT))
      break;
    TArgs.addArgument(TemplateArgumentLoc(
        TemplateArgument(PT), S.Context.getTrivialTypeSourceInfo(PT, Loc)));
  }
  CXXScopeSpec SS;
  ExprResult Callee = S.BuildTemplateIdExpr(SS, SourceLocation(), R,
                                            /*RequiresADL=*/false, &TArgs);
  if (Callee.isInvalid())
    return ExprError();
  SmallVector<Expr *, 4> Args;
  // The function's qualified name, for the errors of its types (spec 20).
  {
    std::string Name = FD->getQualifiedNameAsString();
    QualType StrTy = S.Context.getStringLiteralArrayType(S.Context.CharTy,
                                                         Name.size());
    Args.push_back(StringLiteral::Create(S.Context, Name,
                                         StringLiteralKind::Ordinary,
                                         /*Pascal=*/false, StrTy, Loc));
  }
  // The values of the non-type template parameters, in order (4.3: a value
  // argument is sent like a function argument).
  LookupResult VR(S, &S.Context.Idents.get("__native_values"), Loc,
                  Sema::LookupOrdinaryName);
  VR.setAllowHidden(true);
  if (!S.LookupQualifiedName(VR, Meta) || VR.empty()) {
    S.Diag(Loc, diag::err_native_ref_misuse)
        << "std::meta::__native_values is not declared (include <meta>)";
    return ExprError();
  }
  SmallVector<Expr *, 4> Values;
  if (FunctionTemplateDecl *FT = FD->getDescribedFunctionTemplate()) {
    for (NamedDecl *ND : *FT->getTemplateParameters()) {
      auto *NTTP = dyn_cast<NonTypeTemplateParmDecl>(ND);
      if (!NTTP)
        continue;
      CXXScopeSpec NoSS;
      ExprResult E = S.BuildDeclarationNameExpr(
          NoSS, DeclarationNameInfo(NTTP->getDeclName(), Loc), NTTP);
      if (E.isInvalid())
        return ExprError();
      if (NTTP->isParameterPack()) {
        E = S.ActOnPackExpansion(E.get(), Loc);
        if (E.isInvalid())
          return ExprError();
      }
      Values.push_back(E.get());
    }
  }
  CXXScopeSpec VSS;
  ExprResult ValuesFn = S.BuildDeclarationNameExpr(VSS, VR,
                                                   /*NeedsADL=*/false);
  if (ValuesFn.isInvalid())
    return ExprError();
  ExprResult ValuesCall =
      S.BuildCallExpr(nullptr, ValuesFn.get(), Loc, Values, Loc);
  if (ValuesCall.isInvalid())
    return ExprError();
  Args.push_back(ValuesCall.get());
  for (ParmVarDecl *P : FD->parameters()) {
    QualType T = P->getType();
    bool Pack = P->isParameterPack();
    if (Pack)
      T = T->castAs<PackExpansionType>()->getPattern();
    Expr *E = S.BuildDeclRefExpr(P, T.getNonReferenceType(), VK_LValue, Loc);
    if (Pack) {
      ExprResult X = S.ActOnPackExpansion(E, Loc);
      if (X.isInvalid())
        return ExprError();
      E = X.get();
    }
    Args.push_back(E);
  }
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
  std::string N = printType(T);
  QualType StrTy = S.Context.getStringLiteralArrayType(
      S.Context.CharTy.withConst(), N.size());
  return StringLiteral::Create(S.Context, N, StringLiteralKind::Ordinary,
                               /*Pascal=*/false, StrTy, Loc);
}

ExprResult SemaNative::crossingTypes(CallExpr *Call, unsigned Which) {
  SourceLocation Loc = Call->getBeginLoc();
  NamespaceDecl *Meta = getMetaNamespace(S, Loc);
  auto Find = [&](StringRef Name) -> ClassTemplateDecl * {
    LookupResult R(S, &S.Context.Idents.get(Name), Loc,
                   Sema::LookupOrdinaryName);
    R.setAllowHidden(true);
    if (!Meta || !S.LookupQualifiedName(R, Meta))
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
  return S.BuildCXXTypeConstructExpr(S.Context.getTrivialTypeSourceInfo(
                                         ListTy, Loc),
                                     Loc, {}, Loc,
                                     /*ListInitialization=*/true);
}

std::string SemaNative::printType(QualType T) const {
  // Types are spelled by the names they are known under (4.2): a class
  // given a name by wire_as by that name, everything else by its fully
  // qualified name; template arguments likewise.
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
  if (const auto *FT = T->getAs<FunctionProtoType>()) {
    std::string R = printType(FT->getReturnType()) + " (";
    for (unsigned I = 0, N = FT->getNumParams(); I != N; ++I)
      R += (I ? ", " : "") + printType(FT->getParamType(I));
    return R + ")";
  }
  if (const auto *PT = T->getAs<PointerType>()) {
    QualType Pointee = PT->getPointeeType();
    if (const auto *FT = Pointee->getAs<FunctionProtoType>()) {
      std::string R = printType(FT->getReturnType()) + " (*)(";
      for (unsigned I = 0, N = FT->getNumParams(); I != N; ++I)
        R += (I ? ", " : "") + printType(FT->getParamType(I));
      return R + ")" + Quals;
    }
    return printType(Pointee) + " *" + Quals;
  }
  if (const auto *TD = T->getAsTagDecl()) {
    if (const auto *A = TD->getAttr<TINativeAttr>())
      if (!A->getName().empty()) {
        StringRef N = A->getName();
        N.consume_front("::");
        return "::" + N.str() + Quals;
      }
    if (const auto *Spec = dyn_cast<ClassTemplateSpecializationDecl>(TD)) {
      std::string R;
      llvm::raw_string_ostream OS(R);
      OS << "::";
      Spec->getSpecializedTemplate()->printQualifiedName(OS, P);
      OS << "<";
      const TemplateArgumentList &Args = Spec->getTemplateArgs();
      bool First = true;
      auto PrintArg = [&](const TemplateArgument &A, auto &Self) -> void {
        if (A.getKind() == TemplateArgument::Pack) {
          for (const TemplateArgument &E : A.pack_elements())
            Self(E, Self);
          return;
        }
        if (!First)
          OS << ", ";
        First = false;
        if (A.getKind() == TemplateArgument::Type)
          OS << printType(A.getAsType());
        else
          A.print(P, OS, /*IncludeType=*/true);
      };
      for (const TemplateArgument &A : Args.asArray())
        PrintArg(A, PrintArg);
      OS << ">";
      return R + Quals;
    }
    // A canonical class type has no written scope, so the global prefix is
    // not added by getFullyQualifiedName: add it here (::app::plain, 17).
    std::string N = TypeName::getFullyQualifiedName(
        T.getUnqualifiedType(), S.Context, P, /*WithGlobalNsPrefix=*/true);
    if (!StringRef(N).starts_with("::"))
      N = "::" + N;
    return N + Quals;
  }
  return TypeName::getFullyQualifiedName(T, S.Context, P,
                                         /*WithGlobalNsPrefix=*/true);
}

QualType SemaNative::programTranslation(QualType T, SourceLocation Loc) {
  // std::meta::__native_translation<T>::type, instantiated here: the
  // translate_wire<T> visible where the native call is formed (4.2).
  NamespaceDecl *Meta = getMetaNamespace(S, Loc);
  LookupResult R(S, &S.Context.Idents.get("__native_translation"), Loc,
                 Sema::LookupOrdinaryName);
  R.setAllowHidden(true);
  if (!Meta || !S.LookupQualifiedName(R, Meta))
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
  // The reflection types have their native counterparts by the language
  // (4.4), whatever the translation unit of the call included: a macro call
  // needs no <meta> where it is written.
  QualType C = T.getCanonicalType();
  if (!C.hasQualifiers()) {
    if (C->isMetaInfoType())
      return "::std::meta::native::info";
    if (isTokenSequence(C))
      return "::std::meta::native::token_sequence";
  }
  // What the native code has where the call has T (4.2): T itself, or the
  // type translate_wire<T> names where the call is formed. translate_wire is
  // the compiler's only: the native code does not see it.
  return printType(programTranslation(T, Loc));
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

ExprResult SemaNative::findImplementation(CallExpr *Call,
                                           bool IsSpecialization) {
  SourceLocation Loc = Call->getBeginLoc();
  auto Misuse = [&](const char *What) {
    S.Diag(Loc, diag::err_native_ref_misuse) << What;
    return ExprError();
  };
  if (Call->getNumArgs() < 3)
    return Misuse("expected a name and a function pointer type");
  const auto *Lit =
      dyn_cast<StringLiteral>(Call->getArg(1)->IgnoreParenImpCasts());
  const auto *PT = Call->getArg(2)->getType()->getAs<PointerType>();
  const FunctionProtoType *FnTy =
      PT ? PT->getPointeeType()->getAs<FunctionProtoType>() : nullptr;
  if (!Lit || !FnTy)
    return Misuse("expected a name and a function pointer type");
  StringRef Name = Lit->getString();
  // The template arguments: __tin_type<T>{} (NativeUnitPrelude) for a type
  // T, else the value.
  TemplateArgumentListInfo TArgs(Loc, Loc);
  for (unsigned I = 3, N = Call->getNumArgs(); I != N; ++I) {
    Expr *E = Call->getArg(I);
    QualType T = E->getType();
    const auto *Spec = dyn_cast_or_null<ClassTemplateSpecializationDecl>(
        T->getAsCXXRecordDecl());
    if (const auto *TN = dyn_cast<StringLiteral>(E->IgnoreParenImpCasts())) {
      // A template, by its qualified name.
      TemplateDecl *TD = lookupTemplate(TN->getString(), Loc);
      if (!TD) {
        S.Diag(Loc, diag::err_native_no_type) << TN->getString();
        return ExprError();
      }
      TArgs.addArgument(TemplateArgumentLoc(
          S.Context, TemplateArgument(TemplateName(TD)), Loc,
          NestedNameSpecifierLoc(), Loc));
    } else if (Spec && Spec->getIdentifier() &&
               Spec->getName() == "__tin_type" &&
               Spec->getDeclContext()->isTranslationUnit()) {
      QualType A = Spec->getTemplateArgs()[0].getAsType();
      TArgs.addArgument(TemplateArgumentLoc(
          TemplateArgument(A), S.Context.getTrivialTypeSourceInfo(A, Loc)));
    } else {
      TArgs.addArgument(TemplateArgumentLoc(TemplateArgument(E, /*IsCanonical=*/false), E));
    }
  }

  // The name, looked up from the global namespace.
  SmallVector<StringRef, 4> Parts;
  Name.split(Parts, "::");
  DeclContext *DC = S.Context.getTranslationUnitDecl();
  LookupResult R(S, DeclarationName(), Loc, Sema::LookupOrdinaryName);
  for (unsigned I = 0, N = Parts.size(); I != N; ++I) {
    if (I + 1 == N) {
      R.setLookupName(&S.Context.Idents.get(Parts[I]));
      S.LookupQualifiedName(R, DC);
      break;
    }
    LookupResult NS(S, &S.Context.Idents.get(Parts[I]), Loc,
                    Sema::LookupNamespaceName);
    S.LookupQualifiedName(NS, DC);
    auto *ND = NS.getAsSingle<NamespaceDecl>();
    if (!ND) {
      S.Diag(Loc, diag::err_native_no_function) << Name;
      return ExprError();
    }
    DC = ND;
  }
  SmallVector<FunctionDecl *, 4> Candidates;
  for (NamedDecl *ND : R) {
    NamedDecl *U = ND->getUnderlyingDecl();
    auto *FD = IsSpecialization
                   ? (isa<FunctionTemplateDecl>(U)
                          ? cast<FunctionTemplateDecl>(U)->getTemplatedDecl()
                          : nullptr)
                   : dyn_cast<FunctionDecl>(U);
    if (!FD)
      continue;
    const TINativeAttr *A = nullptr;
    for (const FunctionDecl *Rd : FD->redecls())
      if ((A = Rd->getAttr<TINativeAttr>()))
        break;
    if (!A || !A->getImplementation() ||
        (!A->getName().empty() && A->getName() != Name))
      continue;
    Candidates.push_back(FD);
  }
  if (Candidates.empty()) {
    S.Diag(Loc, diag::err_native_no_function) << Name;
    return ExprError();
  }
  QualType Want(FnTy, 0);
  for (FunctionDecl *FD : Candidates) {
    if (IsSpecialization) {
      // The specialization for exactly these template arguments.
      FunctionDecl *Spec = nullptr;
      sema::TemplateDeductionInfo Info(Loc);
      // The arguments come flattened. A pack followed by other template
      // parameters would take them all: give the arguments up to the end of
      // that pack; the parameters after it are deduced from the type (or
      // have defaults), as where the program calls it.
      TemplateArgumentListInfo Explicit = TArgs;
      TemplateParameterList *TPL =
          FD->getDescribedFunctionTemplate()->getTemplateParameters();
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
      if (S.DeduceTemplateArguments(FD->getDescribedFunctionTemplate(),
                                    &Explicit, Want, Spec, Info,
                                    /*IsAddressOfFunction=*/true) !=
              TemplateDeductionResult::Success ||
          !Spec ||
          Spec->getTemplateSpecializationArgs()->size() !=
              FD->getDescribedFunctionTemplate()
                  ->getTemplateParameters()
                  ->size())
        continue;
      FD = Spec;
    }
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
  // 6: whether the class T has the shape the standard structural rule asks
  // of the class itself (Sema::isStructuralClassShape), a bool.
  if (Op == 6) {
    QualType T = pointeeOfArg(Call);
    if (T.isNull()) {
      S.Diag(Call->getBeginLoc(), diag::err_native_ref_misuse)
          << "expected (T *)nullptr";
      return ExprError();
    }
    const CXXRecordDecl *RD = T->getAsCXXRecordDecl();
    if (RD && !S.RequireCompleteType(Call->getBeginLoc(), T,
                                     diag::err_incomplete_type))
      RD = RD->getDefinition();
    else
      RD = nullptr;
    return CXXBoolLiteralExpr::Create(S.Context,
                                      RD && S.isStructuralClassShape(RD),
                                      S.Context.BoolTy, Call->getBeginLoc());
  }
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
    return O + 2 <= Image.size()
               ? uint32_t(uint8_t(Image[O])) | uint32_t(uint8_t(Image[O + 1])) << 8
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
    Names.push_back(Image.substr(N).take_until([](char C) { return !C; }).str());
  }
  return Names;
}

/// The library \p Lib needs that could not be loaded, to name it when \p Lib
/// fails to load (recon/spec/behavior.md 4.1): from the loader's message on
/// ELF systems, from the DLLs a PE image imports that are found where the
/// loader looks (4.6): neither in \p Dirs, the compiler's directory nor the
/// system directory (not on PATH, not next to \p Lib), else "".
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
    if (Needed != LoadError && llvm::sys::path::filename(Needed) !=
                                   llvm::sys::path::filename(Lib))
      return Needed.str();
    return "";
  }
  std::vector<std::string> Search(Dirs.begin(), Dirs.end());
  static int Anchor;
  Search.push_back(std::string(llvm::sys::path::parent_path(
      llvm::sys::fs::getMainExecutable("clang", &Anchor))));
  if (std::optional<std::string> Root = llvm::sys::Process::GetEnv("SystemRoot"))
    Search.push_back(*Root + "\\System32");
  for (const std::string &Dll : peImports(Image)) {
    StringRef D(Dll);
    // API sets are resolved by the loader itself.
    if (D.starts_with_insensitive("api-ms-") || D.starts_with_insensitive("ext-ms-"))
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
  std::string Needed = missingDependency(absolutePath(Lib), Err,
                                         PPOpts.NativeLibraryDirs);
  if (Needed.empty())
    S.Diag(Loc, diag::err_native_load) << Lib << Err;
  else
    S.Diag(Loc, diag::err_native_load_needed) << Needed << Lib << Err;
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
  if (isolated()) {
    for (size_t I = 0; I != Copies.size(); ++I) {
      uint32_t Handle;
      NativeHelper::Failure F;
      if (Helper->load(Copies[I], Handle, F))
        continue;
      // Named as given, as when loaded in this process.
      if (F.Kind == NativeHelper::Failure::Load && F.Library == Copies[I]) {
        diagnoseLoadFailure(Loc, Given[I], F.Message);
        return false;
      }
      diagnoseHelperFailure(F, "", Loc);
      return false;
    }
  } else {
    std::string Key = llvm::join(Copies, "\n");
    LoadedLibraries &LL = loadedLibraries();
    std::lock_guard<std::mutex> Lock(LL.M);
    for (auto It = LL.Sets.begin(); It != LL.Sets.end();) {
      if (It->first != Key && !It->second.Holders) {
        unload(It->second);
        It = LL.Sets.erase(It);
      } else {
        ++It;
      }
    }
    LoadedLibrarySet &Set = LL.Sets[Key];
    if (Set.Libs.size() != Copies.size()) {
      for (size_t I = Set.Libs.size(); I != Copies.size(); ++I) {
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
    }
    ++Set.Holders;
    HeldLibs = Key;
  }
  LoadedLibs = std::move(Copies);
  State = LibState::Loaded;
  // The compile depends on the libraries it calls: a rebuilt library reruns
  // it (written to -MD as depends_on writes a file).
  for (const std::string &L : Given)
    dependsOn(absolutePath(L));
  return true;
}

/// The target the native code is built for: one named in
/// -fnative-compile-arg= (\p Target stays empty: it is passed as given),
/// else the one the module files were built for (all the same), else the
/// compiler's own (empty). For the MSVC target, the DLL runtime (/MD or
/// /MDd) of the module files (all the same) goes to \p DebugRuntime.
/// The target itself goes to \p Triple.
bool SemaNative::nativeTarget(SourceLocation Loc, llvm::Triple &Triple,
                              std::string &Target, bool &DebugRuntime,
                              bool Quiet) {
  const PreprocessorOptions &PPOpts = S.getPreprocessor().getPreprocessorOpts();
  const std::vector<std::string> &Args = PPOpts.NativeCompileArgs;
  std::string Given = PPOpts.NativeTarget;
  // The last --target of the native compile options, as the driver takes it.
  if (Given.empty())
    forEachOption(Args, llvm::opt::Visibility(options::ClangOption),
                  [&](const llvm::opt::Arg &A, ArrayRef<std::string>) {
                    if (A.getOption().matches(options::OPT_target))
                      Given = A.getValue();
                  });
  std::string FromModules;
  const auto &Builds = PPOpts.NativeModuleBuilds;
  for (size_t I = 0; I != Builds.size(); ++I) {
    if (Builds[I].Triple.empty())
      continue;
    if (FromModules.empty()) {
      FromModules = Builds[I].Triple;
    } else if (llvm::Triple(FromModules) != llvm::Triple(Builds[I].Triple)) {
      if (Quiet)
        return false;
      S.Diag(Loc, diag::err_native_targets_differ)
          << PPOpts.NativeModuleFiles[0] << FromModules
          << PPOpts.NativeModuleFiles[I] << Builds[I].Triple;
      return false;
    }
  }
  if (!PPOpts.NativeTarget.empty())
    Target = PPOpts.NativeTarget; // -fnative-target= is not a compile arg
  else if (Given.empty())
    Target = FromModules;
  // Else the program's target if it runs on this machine (4.5), else this
  // machine's (the compiler's default).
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
  if (!T.isWindowsMSVCEnvironment())
    return true;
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
  // toolchain) when the native code is built for the program's target (4.5).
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
    // versions (4.5), which it imports as the version of its own build.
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
/// types that cross (4.2) can be named there. The unit's text has it, and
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

SemaNative::Entry
SemaNative::getEntry(const std::string &Name, const std::string &Text,
                     const std::string &SharedText,
                     std::function<bool(unsigned)> OnCompileError,
                     SourceLocation Loc) {
  UsedNative = true;
  // An isolated call and one in this process have entries of their own.
  std::string Key = (isolated() ? "isolated\n" : "\n") + Text;
  auto It = Entries.find(Key);
  if (It != Entries.end())
    return It->second;
  // Building and loading the native code reads and writes files.
  auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
  if (!makeCache(Loc, /*Quiet=*/false))
    return {};
  if (!loadLibraries(Loc))
    return {};
  std::vector<NativeBuildCache::Object> Objects;
  NativeBuildCache::Source Src{Name, Text, std::move(OnCompileError)};
  Src.Generated = true;
  Src.Prelude = NativeUnitPrelude;
  NativeBuildCache::Source Shared{Name, SharedText, nullptr};
  Shared.Generated = true;
  Shared.Prelude = NativeUnitPrelude;
  // The module files the text names (call()).
  std::string ModuleOptions;
  for (StringRef Line : llvm::split(StringRef(Text), '\n')) {
    if (!Line.consume_front("// module file "))
      continue;
    ModuleOptions += "'-fmodule-file=" + Line.rsplit(' ').first.str() + "' ";
  }
  NativeBuildCache::Source Sources[] = {std::move(Src), std::move(Shared)};
  if (!Cache->buildObjects(Loc, Sources, ModuleOptions, Objects) ||
      Objects.size() != 2 || Objects[0].Key.empty() || Objects[1].Key.empty())
    return {};
  // On ELF hosts a minimal link: the libraries it needs are loaded already
  // (loadLibraries), and its undefined symbols are theirs.
  std::string LinkOptions;
  bool Minimal = Cache->minimalLinks();
  for (const std::string &L : LoadedLibs) {
    if (Minimal)
      break;
    std::string O = Cache->linkOptionsFor(Loc, L);
    if (O.empty())
      return {};
    LinkOptions += O;
  }
  std::string Lib = Cache->buildLibrary(Loc, Objects, LinkOptions, Minimal);
  if (Lib.empty())
    return {};
  llvm::TimeTraceScope Trace("NativeLoad");
  std::string Err;
  if (isolated()) {
    Entry E;
    uint32_t Handle;
    NativeHelper::Failure F;
    if (!Helper->load(Lib, Handle, F)) {
      diagnoseHelperFailure(F, Name, Loc);
      return {};
    }
    E.Handle = Handle;
    Entries[Key] = E;
    return E;
  }
  llvm::sys::DynamicLibrary DL = loadNativeLibrary(Lib, libraryDirs(), &Err);
  quietNativeRuntimes();
  if (!DL.isValid()) {
    S.Diag(Loc, diag::err_native_load) << Lib << Err;
    return {};
  }
  {
    // Unloaded with the user's libraries it is linked with.
    LoadedLibraries &LL = loadedLibraries();
    std::lock_guard<std::mutex> Lock(LL.M);
    LL.Sets[*HeldLibs].Generated.push_back(DL);
  }
  Entry E;
  E.Call = reinterpret_cast<EntryFn>(
      DL.getAddressOfSymbol("__tin_native_entry"));
  E.Free = reinterpret_cast<FreeFn>(DL.getAddressOfSymbol("__tin_native_free"));
  if (!E.Call || !E.Free) {
    S.Diag(Loc, diag::err_native_entry)
        << Lib << (E.Call ? "__tin_native_free" : "__tin_native_entry");
    return {};
  }
  Entries[Key] = E;
  return E;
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
  // has no effect (4.1). A partition does not know about its module.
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

bool SemaNative::diagnoseOutOfDate(const FunctionDecl *FD,
                                   SourceLocation Loc) {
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

bool SemaNative::runCall(const FunctionDecl *FD, StringRef In, std::string &Out,
                         SourceLocation Loc, InjectionSource Source) {
  // -fnative-calls=: "none" runs no call, nor does "isolated" without the
  // helper (clang-native-helper next to this program) when that is optional
  // (clangd's default). The evaluation fails (note_ti_native_call_failed, by
  // which tools leave out what depends on it); one information note says
  // why. "isolated" runs the calls in the helper; without it, an error.
  const PreprocessorOptions &Opts = S.getPreprocessor().getPreprocessorOpts();
  StringRef Mode = Opts.NativeCalls;
  // 4.1: the module of the function may ask where its calls run; from
  // in-process to isolated always, to in-process under "isolated" with
  // -fnative-calls-override=permissive.
  const Module *OwnerModule = FD ? FD->getOwningModule() : nullptr;
  if (Mode != "none" && OwnerModule && OwnerModule->isNamedModule()) {
    StringRef Owner = OwnerModule->getPrimaryModuleInterfaceName();
    auto It = Policies.find(Owner);
    if (It != Policies.end()) {
      if (It->second.Policy == 1)
        Mode = "isolated";
      else if (Mode == "isolated" && Opts.NativeCallsOverride == "permissive")
        Mode = "in-process";
      else if (Mode == "isolated" && NotGranted.insert(Owner).second)
        S.Diag(Loc, diag::warn_native_policy_not_granted) << Owner;
    }
  }
  llvm::SaveAndRestore KeepMode(CallIsolated, Mode == "isolated");
  if (Mode == "isolated" && !Helper) {
    std::string Program = NativeHelper::find();
    if (!Program.empty()) {
      // The library directories are made absolute against the working
      // directory, which is read from the file system.
      auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
      Helper = std::make_unique<NativeHelper>(Program, libraryDirs());
    } else if (!Opts.NativeHelperOptional) {
      if (!HelperMissing)
        S.Diag(Loc, diag::err_native_helper_missing) << NativeHelper::path();
      HelperMissing = true;
      return false;
    }
  }
  if (Mode == "none" || (Mode == "isolated" && !Helper)) {
    if (NotRunLoc.isInvalid())
      NotRunLoc = Loc;
    return false;
  }
  std::string Name = knownName(FD);
  // The input: the 8-byte length of the values of the template arguments,
  // those values, the arguments (std::meta::__native_call).
  StringRef Values;
  {
    uint64_t Len = 0;
    for (int I = 0; I < 8 && I < (int)In.size(); ++I)
      Len |= uint64_t((unsigned char)In[I]) << (8 * I);
    if (In.size() < 8 + Len) {
      S.Diag(Loc, diag::err_native_ref_misuse) << "malformed native call";
      return false;
    }
    Values = In.substr(8, Len);
    In = In.substr(8 + Len);
  }
  const PreprocessorOptions &PPOpts = S.getPreprocessor().getPreprocessorOpts();
  if (PPOpts.NativeModuleFiles.empty() &&
      S.getLangOpts().NativeMacroLibs.empty()) {
    S.Diag(Loc, diag::err_native_no_code) << Name;
    return false;
  }
  // The generated translation unit: it imports the native version of the
  // module the function belongs to (with its partitions), and no other: the
  // native versions of other modules may import target versions of the same
  // names, and no unit sees both versions of a module (4.5). Without such a
  // module (or a module file of it), every module file given.
  std::string Owner;
  if (const Module *M = FD->getOwningModule())
    if (M->isNamedModule())
      Owner = M->getPrimaryModuleInterfaceName().str();
  // Declared outside any module: the module whose native version has a
  // native implementation known under the name. The native versions of
  // other modules may import the target version of that module.
  if (Owner.empty()) {
    StringRef Wanted = StringRef(Name).ltrim(':');
    for (size_t I = 0; I != PPOpts.NativeModuleBuilds.size() &&
                       I != PPOpts.NativeModuleNames.size() && Owner.empty();
         ++I)
      for (const std::string &N : PPOpts.NativeModuleBuilds[I].Implementations)
        if (StringRef(N).ltrim(':') == Wanted) {
          Owner = StringRef(PPOpts.NativeModuleNames[I]).split(':').first.str();
          break;
        }
  }
  auto OwnedBy = [&](StringRef N) {
    return N == Owner || N.starts_with(Owner + ":");
  };
  bool AnyOwned = !Owner.empty() &&
                  llvm::any_of(PPOpts.NativeModuleNames,
                               [&](const std::string &N) { return OwnedBy(N); });
  std::string Text = "// Generated by clang: native compile-time code "
                     "(recon/spec/behavior.md 4.1).\n";
  std::string Imports;
  for (size_t I = 0; I != PPOpts.NativeModuleFiles.size(); ++I) {
    if (AnyOwned && !OwnedBy(PPOpts.NativeModuleNames[I]))
      continue;
    const std::string &F = PPOpts.NativeModuleFiles[I];
    if (I >= PPOpts.NativeModuleNames.size() ||
        PPOpts.NativeModuleNames[I].empty()) {
      StringRef Version =
          I < PPOpts.NativeModuleBuilds.size()
              ? StringRef(PPOpts.NativeModuleBuilds[I].CompilerVersion)
              : StringRef();
      if (!Version.empty() && Version != getClangFullRepositoryVersion())
        S.Diag(Loc, diag::err_native_module_version)
            << F << Version << getClangFullRepositoryVersion();
      else
        S.Diag(Loc, diag::err_native_module_name) << F;
      return false;
    }
    // Native code is compiled in the program's language mode (4.5): a file
    // of another is refused, as the compiler refuses any module file of
    // another mode, here with both modes named.
    if (I < PPOpts.NativeModuleBuilds.size() &&
        !PPOpts.NativeModuleBuilds[I].LangStandard.empty() &&
        S.getLangOpts().LangStd != LangStandard::lang_unspecified) {
      StringRef Own =
          LangStandard::getLangStandardForKind(S.getLangOpts().LangStd)
              .getName();
      if (PPOpts.NativeModuleBuilds[I].LangStandard != Own) {
        S.Diag(Loc, diag::err_native_module_standard)
            << F << PPOpts.NativeModuleBuilds[I].LangStandard << Own;
        return false;
      }
    }
    // The content of the module file is part of the cache key: read once
    // in a translation unit.
    auto [It, New] = ModuleFileHashes.try_emplace(F);
    if (New) {
      auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
      // Read, not mapped: Windows cannot replace a mapped file, and the
      // build rewrites module files while an editor's clangd compiles. (A
      // file is read rather than mapped only with a null terminator.)
      if (auto Buf = llvm::MemoryBuffer::getFile(absolutePath(F),
                                                 /*IsText=*/false,
                                                 /*RequiresNullTerminator=*/
                                                 true, /*IsVolatile=*/true))
        It->second = md5Hex((*Buf)->getBuffer());
    }
    const std::string &Hash = It->second;
    // getEntry gives the unit exactly the module files named here.
    std::string Abs;
    {
      auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
      Abs = absolutePath(F);
    }
    Text += "// module file " + PPOpts.NativeModuleNames[I] + "=" + Abs + " " +
            Hash + "\n";
    // A partition is not imported: its primary interface brings in what it
    // exports, and the file is still given (-fmodule-file=a:p=...). A native
    // version is imported with `native import`, an ordinary module compiled
    // for the native machine with `import` (4.5).
    if (!StringRef(PPOpts.NativeModuleNames[I]).contains(':'))
      Imports += (I < PPOpts.NativeModuleBuilds.size() &&
                          PPOpts.NativeModuleBuilds[I].NativeVersion
                      ? "native import "
                      : "import ") +
                 PPOpts.NativeModuleNames[I] + ";\n";
  }
  // The type the native function is matched with: each parameter as the
  // native code has it (translate_wire, 4.2); the result too (only
  // std::meta::info has another type there, native::info, 4.4).
  const auto *Proto = FD->getType()->castAs<FunctionProtoType>();
  std::string SigText = nativeSpelling(Proto->getReturnType(), Loc) + " (*)(";
  for (unsigned I = 0, N = Proto->getNumParams(); I != N; ++I)
    SigText += (I ? ", " : "") + nativeSpelling(Proto->getParamType(I), Loc);
  SigText += ")";
  std::string Quoted;
  for (char C : Name)
    if (C != '"' && C != '\\')
      Quoted += C;
  // Template arguments are passed along, all of them: a type or a template
  // by its name, a value sent like a function argument (rebuilt in the
  // generated translation unit with wire<T>::from).
  std::string TArgText;
  // The type arguments, each named on a line of its own in the generated
  // translation unit (__tin_targN), so that a type the native code does not
  // have is reported by its name (4.3, errors at a call).
  struct TypeArg {
    std::string Spelling, Shown;
  };
  std::vector<TypeArg> TypeArgs;
  if (const TemplateArgumentList *TAL = FD->getTemplateSpecializationArgs()) {
    bool Ok = true;
    unsigned ValueIndex = 0;
    std::string ValuesLit = quoteBytes(Values);
    QualType Bad;
    auto AddValue = [&](QualType T) {
      TArgText += ", ::std::meta::__native_value<" + printType(T) + ">(" +
                  ValuesLit + ", " + std::to_string(Values.size()) + ", " +
                  std::to_string(ValueIndex++) + ")";
    };
    auto Add = [&](const TemplateArgument &A, auto &Self) -> void {
      if (!Ok)
        return;
      switch (A.getKind()) {
      case TemplateArgument::Pack:
        for (const TemplateArgument &E : A.pack_elements())
          Self(E, Self);
        return;
      case TemplateArgument::Type:
        // A type argument is passed as what the native code has for it.
        TArgText += ", ::__tin_type<__tin_targ" +
                    std::to_string(TypeArgs.size()) + ">{}";
        TypeArgs.push_back(
            {nativeSpelling(A.getAsType(), Loc), printType(A.getAsType())});
        return;
      case TemplateArgument::Integral:
        AddValue(A.getIntegralType());
        return;
      case TemplateArgument::StructuralValue:
        AddValue(A.getStructuralValueType());
        return;
      case TemplateArgument::Declaration: {
        // A value of class type is a template parameter object; a pointer
        // or a reference does not cross.
        QualType T = A.getParamTypeForDecl();
        if (isa<TemplateParamObjectDecl>(A.getAsDecl()) &&
            !T->isReferenceType() && !T->isPointerType()) {
          AddValue(T.getUnqualifiedType());
          return;
        }
        Bad = T;
        Ok = false;
        return;
      }
      case TemplateArgument::Template: {
        PrintingPolicy P(S.Context.getLangOpts());
        P.SuppressInlineNamespace = llvm::to_underlying(
            PrintingPolicy::SuppressInlineNamespaceMode::All);
        P.SuppressUnwrittenScope = true;
        std::string N;
        llvm::raw_string_ostream OS(N);
        A.getAsTemplate().getAsTemplateDecl()->printQualifiedName(OS, P);
        TArgText += ", \"" + N + "\"";
        return;
      }
      default:
        // A reference or a pointer (Declaration, NullPtr): they do not cross.
        Bad = A.getNonTypeTemplateArgumentType();
        Ok = false;
        return;
      }
    };
    for (const TemplateArgument &A : TAL->asArray())
      Add(A, Add);
    if (!Ok) {
      S.Diag(Loc, diag::err_native_targ) << Name << Bad;
      S.Diag(Loc, diag::note_native_targ)
          << Bad << (Bad->isPointerType() ? 0 : Bad->isReferenceType() ? 1 : 2);
      return false;
    }
  }
  const std::string BaseText = Text;
  // The catch of the exceptions of the types every unit with these imports
  // has (the snapshot): compiled once for them, linked into each unit.
  const std::string SharedText =
      BaseText + NativeUnitPrelude + Imports + CrossingSnapshotLine +
      "bool ::std::meta::__native_shared_catch(const ::std::exception_ptr "
      "&__e, ::std::string &__res) {\n"
      "  return ::std::meta::__native_catch(__e, __res, "
      "__builtin_ti_native_ref(4, (int *)nullptr, 2), "
      "::std::meta::__native_basic_types{}, "
      "::std::meta::__native_types<>{});\n}\n";
  static const char EntryTail[] =
      "#ifdef _WIN32\n__declspec(dllexport)\n#endif\n"
      "extern \"C\" void __tin_native_free(char *__p) "
      "{ ::std::meta::__native_free(__p); }\n";
  // The reflections native code obtains during the call (4.4): the handles
  // of the arguments were made while they were sent.
  beginCallFrame();
  Frames.back().Loc = Loc;
  Frames.back().Source = Source;
  LastWhere = APValue();
  llvm::scope_exit EndFrame([&] { endCallFrame(); });

  // The library types that cross (4.2) can be named there.
  Text = BaseText + NativeUnitPrelude + Imports + CrossingSnapshotLine;
  unsigned FirstTypeLine = llvm::count(Text, '\n') + 1;
  for (size_t I = 0; I != TypeArgs.size(); ++I)
    Text += "using __tin_targ" + std::to_string(I) + " = " +
            TypeArgs[I].Spelling + ";\n";
  Text +=
      std::string(
          "#ifdef _WIN32\n__declspec(dllexport)\n#endif\n"
          "extern \"C\" int __tin_native_entry(const char *__input, unsigned "
          "long long __n, char **__output, unsigned long long *__outn) {\n"
          "  return ::std::meta::__native_thunk(__builtin_ti_native_ref(") +
      (FD->getTemplateSpecializationArgs() ? "2" : "1") + ", \"" + Quoted +
      "\", static_cast<" + SigText + ">(nullptr)" + TArgText +
      "), __input, __n, __output, __outn);\n}\n" + EntryTail;

  // An error on the line of a type argument: the native code has no type
  // of that name. FirstTypeLine: the first line of the names checked.
  auto OnCompileError = [&](unsigned Line) {
    if (Line < FirstTypeLine || Line >= FirstTypeLine + TypeArgs.size())
      return false;
    S.Diag(Loc, diag::err_native_no_type_arg)
        << TypeArgs[Line - FirstTypeLine].Shown << Name;
    return true;
  };
  // Runs entry E with input I.
  auto Run = [&](const Entry &E, StringRef I, int &Status) {
    ++CallsRun;
    ConstevalProfiler::NativeScope Profile(
        S.getASTContext(), ConstevalProfiler::EntryKind::Native, FD);
    Out.clear();
    if (E.Handle) {
      NativeHelper::Failure F;
      auto Ask = [&](StringRef Query, std::string &Answer) {
        return answerQuery(Query, Answer);
      };
      if (!Helper->call(*E.Handle, I, Status, Out, F, Ask)) {
        diagnoseHelperFailure(F, Name, Loc);
        return false;
      }
      return true;
    }
    char *Buf = nullptr;
    unsigned long long N = 0;
    installInProcessHost();
    SemaNative *Prev = exchangeActive(this);
    unsigned long Exception = 0;
    std::optional<RunningCall> Outer =
        std::exchange(Running, RunningCall{Name, Loc});
    {
      native::CallStateScope State;
      Status = native::callGuarded(E.Call, I.data(), I.size(), &Buf, &N,
                                   Exception);
    }
    Running = std::move(Outer);
    exchangeActive(Prev);
    if (Exception) {
      std::string Code;
      llvm::raw_string_ostream(Code) << llvm::format_hex(Exception, 10);
      S.Diag(Loc, diag::err_native_crashed) << Name << Code;
      return false;
    }
    if (Buf) {
      Out.assign(Buf, N);
      E.Free(Buf);
    }
    return true;
  };
  auto Load = [&](const std::string &T, std::function<bool(unsigned)> OnError) {
    ConstevalProfiler::NativeScope Profile(
        S.getASTContext(), ConstevalProfiler::EntryKind::NativeLoad, FD);
    return getEntry(Name, T, SharedText, std::move(OnError), Loc);
  };

  Entry E = Load(Text, OnCompileError);
  if (!E.valid())
    return false;
  int Status = 0;
  if (!Run(E, In, Status))
    return false;
  // An exception of a type the unit does not catch: the native code keeps
  // it, and a unit of its own names the type (by the runtime's spelling)
  // and catches it (4.3: an exception crosses if its type does). The
  // function ran once.
  if (Status == 2 && Out.size() > 8) {
    std::string Address = Out.substr(0, 8), Thrown = Out.substr(8);
    std::string CatchText =
        BaseText + NativeUnitPrelude + Imports + CrossingSnapshotLine;
    unsigned ThrownLine = llvm::count(CatchText, '\n') + 1;
    CatchText += "using __tin_thrown = " + Thrown + ";\n" +
                 "#ifdef _WIN32\n__declspec(dllexport)\n#endif\n"
                 "extern \"C\" int __tin_native_entry(const char *__input, "
                 "unsigned long long __n, char **__output, unsigned long long "
                 "*__outn) {\n  return ::std::meta::__native_catch_pending<"
                 "::std::meta::__native_types<__tin_thrown>>(__input, __n, "
                 "__output, __outn);\n}\n" +
                 EntryTail;
    // A thrown type the native code cannot name does not cross.
    auto OnCatchError = [&](unsigned Line) {
      if (Line != ThrownLine)
        return false;
      S.Diag(Loc, diag::err_native_exception) << Name << 1 << Thrown;
      return true;
    };
    Entry C = Load(CatchText, OnCatchError);
    if (!C.valid() || !Run(C, Address, Status))
      return false;
  }
  switch (Status) {
  case 0:
    // The result: a value ('v'), or an exception that crosses ('x': its
    // type's name and its value), thrown at the call (__native_call).
    Out.insert(0, 1, 'v');
    return true;
  case 3:
    Out.insert(0, 1, 'x');
    return true;
  case 5: {
    // A std::meta::native::exception (4.4): the 8-byte handle of where()
    // and the message; thrown at the call as a std::meta::exception ('n').
    uint64_t H = 0;
    for (int I = 0; I < 8 && I < (int)Out.size(); ++I)
      H |= uint64_t((unsigned char)Out[I]) << (8 * I);
    if (const APValue *W = H ? reflectionOf(H) : nullptr)
      LastWhere = *W;
    Out = "n" + (Out.size() > 8 ? Out.substr(8) : std::string());
    return true;
  }
  case 1: {
    // A std::meta::bad_wire in the native code (__native_thunk): 'a' (reading
    // an argument), 'r' (writing the result), 'x' (writing an exception) or
    // '-', the type, its what().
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
