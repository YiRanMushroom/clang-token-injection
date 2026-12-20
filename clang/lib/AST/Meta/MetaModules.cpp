//===--- MetaModules.cpp - Metafunctions: modules -------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Modules: __builtin_ti_module and
// __builtin_ti_module_query (BuiltinsTokenInjection.td), for the <meta>
// functions of clang/lib/Headers/cxx/__meta/modules.h. Routed from the
// TokenInjection group (MetaTokens.cpp).
//
//===----------------------------------------------------------------------===//

#include "MetaEval.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/TokenInjectionSema.h"
#include "clang/AST/TokenSequence.h"
#include "clang/Basic/DiagnosticMeta.h"
#include "clang/Basic/Module.h"
#include "clang/Basic/TokenKinds.h"

using namespace clang;
using namespace clang::meta;

/// The entity \p R reflects, for is_exported and add_module_export: null
/// (after an error, which is an exception) for a namespace, a namespace
/// alias and what is not an entity.
static const Decl *getExportableEntity(MetaContext &Ctx, ReflectionValue R,
                                       StringRef Name,
                                       bool AllowNamespace = false) {
  // add_module_export of a namespace: as if export were written on it.
  if (AllowNamespace && R.isNamespace())
    if (const auto *NS = dyn_cast_if_present<NamespaceDecl>(R.getDecl()))
      return NS;
  if (R.isNamespace()) {
    Ctx.fail(diag::note_meta_library_error)
        << (Name + ": a namespace or namespace alias cannot be asked").str();
    return nullptr;
  }
  const Decl *D = nullptr;
  if (R.isDeclaration() || R.isTemplate() || R.isType())
    D = R.getDecl();
  else if (R.isMacro()) // A macro template: its template.
    D = R.castAsMacro()->getDescribedFunctionTemplate()
            ? static_cast<const Decl *>(
                  R.castAsMacro()->getDescribedFunctionTemplate())
            : R.castAsMacro();
  if (!D) {
    failExpectedReflection(Ctx, "an entity", R);
    return nullptr;
  }
  return D;
}

/// Whether \p D is declared with export, or made exported by
/// add_module_export: a namespace-scope declaration attached to a named
/// module that is visible to importers. Members, entities of an unnamed
/// namespace and everything outside named modules are not.
bool clang::isExportedEntity(const Decl *D) {
  if (const auto *TD = dyn_cast<TemplateDecl>(D))
    if (const Decl *Pattern = TD->getTemplatedDecl())
      D = Pattern;
  // An enumerator is not a declaration export can be written on.
  if (isa<EnumConstantDecl>(D) ||
      !D->getDeclContext()->getRedeclContext()->isFileContext() ||
      D->isInAnonymousNamespace())
    return false;
  for (const Decl *R : D->redecls()) {
    if (!R->isInNamedModule())
      continue;
    switch (R->getModuleOwnershipKind()) {
    case Decl::ModuleOwnershipKind::Visible:
    case Decl::ModuleOwnershipKind::VisibleWhenImported:
      return true;
    default:
      break;
    }
  }
  return false;
}

/// The module name the tokens of \p R spell (identifiers, '.' and ':'),
/// or false after an error.
static bool getModuleName(MetaContext &Ctx, ReflectionValue R,
                          std::string &Name) {
  if (!R.isTokenSequence()) {
    failExpectedReflection(Ctx, "a token sequence", R);
    return false;
  }
  for (const Token &T : R.castAsTokenSequence()->tokens()) {
    if (T.is(tok::identifier) || T.getIdentifierInfo())
      Name += T.getIdentifierInfo()->getName();
    else if (T.isOneOf(tok::period, tok::colon))
      Name += tok::getPunctuatorSpelling(T.getKind());
    else {
      Ctx.failHard(diag::note_meta_library_error)
          << "reflect_module!: the argument is not a module name";
      return false;
    }
  }
  if (Name.empty()) {
    Ctx.failHard(diag::note_meta_library_error)
        << "reflect_module!: the argument is not a module name";
    return false;
  }
  return true;
}

/// What add_module_export of \p Which (a module, or an entity) gave:
/// nothing, or the error, \p NotExportable if it cannot be exported.
static bool moduleExportResult(MetaContext &Ctx,
                               TokenInjectionSema::ModuleExportResult Which,
                               const std::string &NotExportable,
                               APValue &Result) {
  switch (Which) {
  case TokenInjectionSema::ModuleExportResult::Exported:
    Result = APValue(ReflectionValue());
    return true;
  case TokenInjectionSema::ModuleExportResult::NotInterfaceUnit:
    Ctx.fail(diag::note_meta_library_error)
        << "cannot export from this translation unit: it is not a module "
           "interface unit";
    return false;
  case TokenInjectionSema::ModuleExportResult::NotExportable:
    Ctx.fail(diag::note_meta_library_error) << NotExportable;
    return false;
  }
  llvm_unreachable("unknown module export result");
}

/// The name of \p D in an error, qualified.
static std::string exportedName(const Decl *D) {
  if (const auto *ND = dyn_cast<NamedDecl>(D))
    return ND->getQualifiedNameAsString();
  return "the declaration";
}

/// add_module_export(r): a module as `export import`, a using-declaration
/// or another entity as `export using`.
static bool addModuleExport(MetaContext &Ctx, TokenInjectionSema &TIS,
                            ReflectionValue R, APValue &Result) {
  if (R.isModule())
    return moduleExportResult(
        Ctx,
        TIS.addModuleReexport(R.castAsModule(), Ctx.getMetafunctionCallRange()),
        "cannot export module '" + R.castAsModule()->getFullModuleName() +
            "': this translation unit does not import it",
        Result);
  const Decl *D = R.isUsingDeclaration()
                      ? R.castAsUsingDeclaration()
                      : getExportableEntity(Ctx, R, "add_module_export",
                                            /*AllowNamespace=*/true);
  if (!D)
    return false;
  return moduleExportResult(
      Ctx,
      TIS.addModuleExport(const_cast<Decl *>(D),
                          Ctx.getMetafunctionCallRange()),
      "cannot export '" + exportedName(D) +
          "': it is not a namespace-scope entity of this module that can be "
          "exported",
      Result);
}

/// 0 (): current_module. 1 (s): the module named by the tokens s, which must
/// be imported (reflect_module!). 2 (r): add_module_export.
bool meta::evaluateModule(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                          APValue &Result) {
  int64_t Op = Args[0].getInt().getSExtValue();
  ASTContext &C = Ctx.getASTContext();
  if (Op == 0) {
    const Module *M = C.getCurrentNamedModule();
    Result = APValue(M ? ReflectionValue::makeModule(M) : ReflectionValue());
    return true;
  }
  TokenInjectionSema *TIS = Ctx.getEffectsHost();
  if (!TIS) {
    if (Ctx.getEvaluatorKind() == EvaluatorKind::Classic)
      return Ctx.failUnsupported();
    return false;
  }
  if (Op == 1) {
    std::string Name;
    if (!getModuleName(Ctx, Args[1].getReflection(), Name))
      return false;
    const Module *M = TIS->findImportedModule(Name);
    if (!M) {
      Ctx.failHard(diag::note_meta_library_error)
          << ("module " + Name + " is not imported by this translation unit");
      return false;
    }
    Result = APValue(ReflectionValue::makeModule(M));
    return true;
  }
  if (Op == 2)
    return addModuleExport(Ctx, *TIS, Args[1].getReflection(), Result);
  Ctx.failHard(diag::note_meta_library_error)
      << "unknown operation of __builtin_ti_module";
  return false;
}

/// 0 (r): is_exported.
bool meta::evaluateModuleQuery(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                               APValue &Result) {
  // is_native_module: whether this is the native build.
  if (Args[0].getInt().getSExtValue() == 1) {
    Result = Ctx.makeInt(Ctx.getLangOpts().GcppNativeBuild ? 1 : 0);
    return true;
  }
  // A using-declaration: whether it is exported (written with export, or
  // after add_module_export), as an entity is.
  const ReflectionValue &R = Args[1].getReflection();
  const Decl *D = R.isUsingDeclaration()
                      ? R.castAsUsingDeclaration()
                      : getExportableEntity(Ctx, R, "is_exported");
  if (!D)
    return false;
  Result = Ctx.makeInt(isExportedEntity(D) ? 1 : 0);
  return true;
}
