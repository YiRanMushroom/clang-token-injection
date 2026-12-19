//===--- MetaPredicates.cpp - Metafunctions: Predicates -------------------===//
//
// Copyright 2024 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The predicate metafunction builtins (is_*, has_* on reflections), for both
// constant evaluators.
// Builtins: clang/include/clang/Basic/BuiltinsMetaPredicates.td.
//
// Adapted from bloomberg/clang-p2996, branch p2996, commit 562409c7942,
// clang/lib/AST/ExprConstantMeta.cpp:4072-5676 (is_virtual ...
// is_user_declared, has_template_arguments): one function per predicate there,
// one case here, on ReflectionValue instead of the fork's APValue
// reflections. Where the fork
// and the working draft ([meta.reflection.queries]) disagree, this follows
// the draft:
//   - is_bit_field is false for a structured binding that refers to a
//     bit-field (a binding is not a bit-field);
//   - is_special_member_function is false for templates;
//   - the linkage predicates hold only for variables, functions, types
//     (classes and enumerations, not aliases), templates and namespaces, not
//     for objects and values;
//   - has_static_storage_duration and friends do not apply to structured
//     bindings; is_noexcept only to functions and function types;
//   - is_const and is_volatile look at type_of(r) where r has a type, else at
//     dealias(r), through array types;
//   - is_operator_function and is_class_member / is_namespace_member follow
//     the draft's definitions (enumerators of unscoped enumerations are
//     members of the enclosing scope, aliases and templates are members).
// New: has_c_language_linkage, is_vararg_function (later papers; the fork has
// has_ellipsis_parameter); has_definition, is_inline, is_macro,
// is_constexpr, is_immediate_function and is_using_declaration (extensions).
//
//===----------------------------------------------------------------------===//

#include "MetaEval.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Attr.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/MetaSema.h"
#include "clang/Basic/Builtins.h"

using namespace clang;
using namespace clang::meta;

namespace {

/// The function a reflection represents, or null.
const FunctionDecl *getFunction(ReflectionValue R) {
  return R.isDeclaration() ? dyn_cast<FunctionDecl>(R.castAsDeclaration())
                           : nullptr;
}

const CXXMethodDecl *getMethod(ReflectionValue R) {
  return dyn_cast_if_present<CXXMethodDecl>(getFunction(R));
}

const CXXConstructorDecl *getConstructor(ReflectionValue R) {
  return dyn_cast_if_present<CXXConstructorDecl>(getFunction(R));
}

/// The variable a reflection represents, or null. A function parameter
/// reflected as a parameter (P3096) is not a variable; reflected as a
/// declaration (^^p), it is.
const VarDecl *getVariable(ReflectionValue R) {
  return R.isDeclaration() ? dyn_cast<VarDecl>(R.castAsDeclaration()) : nullptr;
}

/// The non-static data member or unnamed bit-field a reflection represents,
/// or null.
const FieldDecl *getField(ReflectionValue R) {
  return R.isDeclaration() ? dyn_cast<FieldDecl>(R.castAsDeclaration())
                           : nullptr;
}

/// The template a reflection represents, or null.
const TemplateDecl *getTemplate(ReflectionValue R) {
  return R.isTemplate() ? R.castAsTemplate().getAsTemplateDecl() : nullptr;
}

/// The function a function template declares, or null.
const FunctionDecl *getTemplatedFunction(ReflectionValue R) {
  if (const auto *FTD =
          dyn_cast_if_present<FunctionTemplateDecl>(getTemplate(R)))
    return FTD->getTemplatedDecl();
  return nullptr;
}

/// Whether \p T, a type reflection's operand, names a type alias.
bool isAlias(QualType T) { return isTypeAliasAsReflectionName(T); }

/// The function type a reflection of a type represents, if it is one.
const FunctionProtoType *getFunctionType(ReflectionValue R) {
  return R.isType() ? R.castAsType()->getAs<FunctionProtoType>() : nullptr;
}

/// The declaration whose scope decides is_class_member and
/// is_namespace_member: the declaration of the entity, alias or template a
/// reflection represents; for an enumerator of an unscoped enumeration, the
/// enumeration ([class.mem.general], [basic.namespace.general]). Null for
/// the global namespace, enumerators of scoped enumerations, and reflections
/// of anything that is not a member of a scope.
const Decl *getMemberDecl(ReflectionValue R) {
  switch (R.getKind()) {
  case ReflectionKind::Declaration: {
    const ValueDecl *D = R.castAsDeclaration();
    if (const auto *ECD = dyn_cast<EnumConstantDecl>(D)) {
      const auto *ED = cast<EnumDecl>(ECD->getDeclContext());
      return ED->isScoped() ? nullptr : ED;
    }
    return D;
  }
  case ReflectionKind::Type:
    return findTypeDecl(R.castAsType());
  case ReflectionKind::Template:
    return getTemplate(R);
  case ReflectionKind::Namespace: {
    const Decl *D = R.castAsNamespace();
    return isa<TranslationUnitDecl>(D) ? nullptr : D;
  }
  case ReflectionKind::Null:
  case ReflectionKind::Value:
  case ReflectionKind::Object:
  case ReflectionKind::Parameter:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::Annotation:
  case ReflectionKind::TokenSequence:
  case ReflectionKind::FunctionBody:
  case ReflectionKind::ClassDefinition:
  case ReflectionKind::BaseDescription:
  case ReflectionKind::Preprocessor:
  case ReflectionKind::Module:
  case ReflectionKind::UsingDeclaration:
  case ReflectionKind::Macro:
    return nullptr;
  }
  llvm_unreachable("unknown reflection kind");
}

/// The scope that \p R is a member of (transparent contexts such as linkage
/// specifications and unscoped enumerations skipped), or null.
const DeclContext *getMemberScope(ReflectionValue R) {
  const Decl *D = getMemberDecl(R);
  if (!D)
    return nullptr;
  const DeclContext *DC = D->getDeclContext();
  return DC ? DC->getRedeclContext() : nullptr;
}

/// The declaration whose name's linkage the linkage predicates ask about: a
/// variable, function, class or enumeration (not an alias), template or
/// namespace; null for anything else.
const NamedDecl *getLinkageDecl(ReflectionValue R) {
  switch (R.getKind()) {
  case ReflectionKind::Declaration: {
    const ValueDecl *D = R.castAsDeclaration();
    return isa<VarDecl, FunctionDecl>(D) ? D : nullptr;
  }
  case ReflectionKind::Type: {
    QualType T = R.castAsType();
    return isAlias(T) ? nullptr : T->getAsTagDecl();
  }
  case ReflectionKind::Template:
    return getTemplate(R);
  case ReflectionKind::Namespace:
    return dyn_cast<NamedDecl>(R.castAsNamespace());
  case ReflectionKind::Null:
  case ReflectionKind::Value:
  case ReflectionKind::Object:
  case ReflectionKind::Parameter:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::Annotation:
  case ReflectionKind::TokenSequence:
  case ReflectionKind::FunctionBody:
  case ReflectionKind::ClassDefinition:
  case ReflectionKind::BaseDescription:
  case ReflectionKind::Preprocessor:
  case ReflectionKind::Module:
  case ReflectionKind::UsingDeclaration:
  case ReflectionKind::Macro:
    return nullptr;
  }
  llvm_unreachable("unknown reflection kind");
}

std::optional<Linkage> getLinkage(ReflectionValue R) {
  if (const NamedDecl *ND = getLinkageDecl(R))
    return ND->getFormalLinkage();
  return std::nullopt;
}

/// The type is_const and is_volatile look at ([meta.reflection.queries]):
/// type_of(r) if has-type(r), otherwise dealias(r); null if that is not a
/// type.
QualType getTypeForQualifierQuery(ReflectionValue R) {
  switch (R.getKind()) {
  case ReflectionKind::Type:
    return desugarType(R.castAsType(), /*UnwrapAliases=*/true,
                       /*DropCV=*/false, /*DropRefs=*/false);
  case ReflectionKind::Declaration: {
    const ValueDecl *D = R.castAsDeclaration();
    // Constructors and destructors have no type in this sense.
    if (isa<CXXConstructorDecl, CXXDestructorDecl>(D))
      return QualType();
    return D->getType();
  }
  case ReflectionKind::Value:
  case ReflectionKind::Object:
    return R.castAsConstant()->getType();
  case ReflectionKind::Parameter:
    // The type in the function's parameter-type-list: top-level cv dropped.
    return R.castAsParameter()->getType().getUnqualifiedType();
  case ReflectionKind::BaseSpecifier:
    return R.castAsBaseSpecifier()->getBaseSpecifier()->getType();
  case ReflectionKind::DataMemberSpec:
    return R.castAsDataMemberSpec()->getInfo().Type;
  case ReflectionKind::Null:
  case ReflectionKind::Template:
  case ReflectionKind::Namespace:
  case ReflectionKind::Annotation: // FIXME: the type of the annotation.
  case ReflectionKind::TokenSequence:
  case ReflectionKind::FunctionBody:
  case ReflectionKind::ClassDefinition:
  case ReflectionKind::BaseDescription:
  case ReflectionKind::Preprocessor:
  case ReflectionKind::Module:
  case ReflectionKind::UsingDeclaration:
  case ReflectionKind::Macro:
    return QualType();
  }
  llvm_unreachable("unknown reflection kind");
}

bool isConstOrVolatile(const ASTContext &C, ReflectionValue R, bool Volatile) {
  QualType T = getTypeForQualifierQuery(R);
  if (T.isNull())
    return false;
  if (const auto *FPT = T->getAs<FunctionProtoType>())
    return Volatile ? FPT->isVolatile() : FPT->isConst();
  T = C.getBaseElementType(T);
  return Volatile ? T.isVolatileQualified() : T.isConstQualified();
}

bool hasRefQualifier(ReflectionValue R, RefQualifierKind RQ) {
  const FunctionProtoType *FPT = getFunctionType(R);
  if (const FunctionDecl *FD = getFunction(R))
    FPT = FD->getType()->getAs<FunctionProtoType>();
  return FPT && FPT->getRefQualifier() == RQ;
}

bool hasStorageDuration(ReflectionValue R, StorageDuration SD) {
  if (const VarDecl *VD = getVariable(R))
    return VD->getStorageDuration() == SD;
  // Objects (template parameter objects, string literal objects, ...).
  return SD == SD_Static && R.isObject();
}

bool isDefaulted(const FunctionDecl *FD) {
  for (const FunctionDecl *Redecl : FD->redecls())
    if (Redecl->isDefaulted())
      return true;
  return false;
}

/// is_noexcept ([meta.reflection.queries]): a noexcept function type, or a
/// function with a non-throwing exception specification. An exception
/// specification that is not instantiated or evaluated yet is completed
/// through Sema first.
bool evaluateIsNoexcept(MetaContext &Ctx, ReflectionValue R, bool &Result) {
  if (const FunctionProtoType *FPT = getFunctionType(R)) {
    Result = isFunctionOrMethodNoexcept(QualType(FPT, 0));
    return true;
  }
  const FunctionDecl *FD = getFunction(R);
  if (!FD) {
    Result = false;
    return true;
  }
  const auto *FPT = FD->getType()->getAs<FunctionProtoType>();
  if (FPT && isUnresolvedExceptionSpec(FPT->getExceptionSpecType())) {
    MetaSema *Sema = Ctx.requireMetaSema();
    if (!Sema)
      return false;
    Sema->ensureInstantiationOfExceptionSpec(Ctx.getLoc(),
                                             const_cast<FunctionDecl *>(FD));
  }
  Result = isFunctionOrMethodNoexcept(FD->getType());
  return true;
}

bool hasTemplateArguments(ReflectionValue R) {
  if (R.isType())
    return isTemplateSpecialization(R.castAsType());
  if (const FunctionDecl *FD = getFunction(R))
    return FD->getTemplateSpecializationArgs() != nullptr;
  if (const VarDecl *VD = getVariable(R))
    return isa<VarTemplateSpecializationDecl>(VD);
  return false;
}

//===----------------------------------------------------------------------===//
// has_definition and is_inline
//
// Both ask the declarations seen where the call is evaluated. An
// instantiation that is not instantiated yet is asked through the declaration
// it would be instantiated from (its pattern), as instantiation would.
//===----------------------------------------------------------------------===//

/// Whether the function \p FD is defined: it has a body (also one waiting to
/// be parsed at the end of its class), or is deleted or defaulted.
bool isFunctionDefined(const FunctionDecl *FD) {
  if (FD->isDefined())
    return true;
  const FunctionDecl *Pattern =
      FD->getTemplateInstantiationPattern(/*ForDefinition=*/true);
  return Pattern && Pattern != FD && Pattern->isDefined();
}

/// Whether the variable \p VD is defined: the declarations seen so far
/// include a definition ([basic.def]: a non-inline static data member
/// declared in its class, or an extern declaration without initializer, is
/// not one).
bool isVariableDefined(ASTContext &C, const VarDecl *VD) {
  if (VD->hasDefinition(C) != VarDecl::DeclarationOnly)
    return true;
  if (!isTemplateInstantiation(VD->getTemplateSpecializationKind()))
    return false;
  const VarDecl *Pattern = VD->getTemplateInstantiationPattern();
  return Pattern && Pattern != VD &&
         Pattern->hasDefinition(C) != VarDecl::DeclarationOnly;
}

/// Whether the class or enumeration \p TD is defined: complete, and not
/// being defined (consistent with is_complete_type inside the class). Sets
/// \p Failed if the answer needs Sema and there is none.
bool isTagDefined(MetaContext &Ctx, const TagDecl *TD, bool &Failed) {
  if (const TagDecl *Def = TD->getDefinition())
    return Def->isCompleteDefinition() && !Def->isBeingDefined();
  const TagDecl *Pattern = nullptr;
  if (const auto *Spec = dyn_cast<ClassTemplateSpecializationDecl>(TD)) {
    // The partial specialization it would be instantiated from is chosen
    // now (later partial specializations may change the choice).
    if (Spec->getSpecializationKind() == TSK_ExplicitSpecialization)
      return false;
    MetaSema *Sema = Ctx.requireMetaSema();
    if (!Sema) {
      Failed = true;
      return false;
    }
    Pattern = Sema->findInstantiationPattern(
        Ctx.getLoc(), const_cast<ClassTemplateSpecializationDecl *>(Spec));
  } else if (const auto *RD = dyn_cast<CXXRecordDecl>(TD)) {
    Pattern = RD->getTemplateInstantiationPattern();
  } else if (const auto *ED = dyn_cast<EnumDecl>(TD)) {
    Pattern = ED->getTemplateInstantiationPattern();
  }
  return Pattern && Pattern != TD && isTagDefined(Ctx, Pattern, Failed);
}

/// has_definition(r): whether the entity \p R represents is defined where
/// the call is evaluated. Aliases, namespaces, concepts, non-static data
/// members, enumerators and structured bindings always are; reflections of
/// anything else that has no definitions (types that are not classes or
/// enumerations, values, objects, parameters, bases, annotations, ...) are
/// errors.
bool evaluateHasDefinition(MetaContext &Ctx, ReflectionValue R, bool &Result) {
  ASTContext &C = Ctx.getASTContext();
  bool Failed = false;
  switch (R.getKind()) {
  case ReflectionKind::Declaration: {
    const ValueDecl *D = R.castAsDeclaration();
    if (const auto *FD = dyn_cast<FunctionDecl>(D)) {
      Result = isFunctionDefined(FD);
      return true;
    }
    if (isa<ParmVarDecl>(D))
      break;
    if (const auto *VD = dyn_cast<VarDecl>(D)) {
      Result = isVariableDefined(C, VD);
      return true;
    }
    if (isa<FieldDecl, IndirectFieldDecl, EnumConstantDecl, BindingDecl>(D)) {
      Result = true;
      return true;
    }
    break;
  }
  case ReflectionKind::Type: {
    QualType T = R.castAsType();
    if (isAlias(T)) {
      Result = true;
      return true;
    }
    if (const TagDecl *TD = T->getAsTagDecl()) {
      Result = isTagDefined(Ctx, TD, Failed);
      return !Failed;
    }
    break;
  }
  case ReflectionKind::Template: {
    const TemplateDecl *TD = getTemplate(R);
    if (isa_and_present<ConceptDecl, TypeAliasTemplateDecl>(TD)) {
      Result = true;
      return true;
    }
    if (const auto *CTD = dyn_cast_if_present<ClassTemplateDecl>(TD)) {
      Result = isTagDefined(Ctx, CTD->getTemplatedDecl(), Failed);
      return !Failed;
    }
    if (const auto *FTD = dyn_cast_if_present<FunctionTemplateDecl>(TD)) {
      Result = isFunctionDefined(FTD->getTemplatedDecl());
      return true;
    }
    if (const auto *VTD = dyn_cast_if_present<VarTemplateDecl>(TD)) {
      Result = isVariableDefined(C, VTD->getTemplatedDecl());
      return true;
    }
    break;
  }
  case ReflectionKind::Namespace:
    Result = true;
    return true;
  case ReflectionKind::Null:
  case ReflectionKind::Value:
  case ReflectionKind::Object:
  case ReflectionKind::Parameter:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::Annotation:
  case ReflectionKind::TokenSequence:
  case ReflectionKind::FunctionBody:
  case ReflectionKind::ClassDefinition:
  case ReflectionKind::BaseDescription:
  case ReflectionKind::Preprocessor:
  case ReflectionKind::Module:
  case ReflectionKind::UsingDeclaration:
  case ReflectionKind::Macro:
    break;
  }
  return failExpectedReflection(Ctx, "an entity that has a definition", R);
}

/// is_inline(r): an inline variable (also a constexpr static data member),
/// an inline function (also one implicitly inline: defined in its class,
/// constexpr, consteval, deleted) or an inline namespace; a variable or
/// function template, or an instantiation, by its pattern. False for
/// anything else.
bool isInline(ReflectionValue R) {
  const Decl *D = nullptr;
  if (R.isDeclaration())
    D = R.castAsDeclaration();
  else if (const TemplateDecl *TD = getTemplate(R))
    D = TD->getTemplatedDecl();
  else if (R.isNamespace())
    D = R.castAsNamespace();
  if (const auto *FD = dyn_cast_if_present<FunctionDecl>(D)) {
    if (const FunctionDecl *Pattern =
            FD->getTemplateInstantiationPattern(/*ForDefinition=*/true))
      FD = Pattern;
    return llvm::any_of(FD->redecls(), [](const FunctionDecl *Redecl) {
      return Redecl->isInlined();
    });
  }
  if (const auto *VD = dyn_cast_if_present<VarDecl>(D)) {
    if (isTemplateInstantiation(VD->getTemplateSpecializationKind()))
      if (const VarDecl *Pattern = VD->getTemplateInstantiationPattern())
        VD = Pattern;
    return llvm::any_of(VD->redecls(), [](const VarDecl *Redecl) {
      return Redecl->isInline();
    });
  }
  if (const auto *ND = dyn_cast_if_present<NamespaceDecl>(D))
    return ND->isInline();
  return false;
}

/// What a reflection represents: the value of the predicate \p BuiltinID on \p
/// R; nullopt if it is not one of these.
std::optional<bool> isKind(unsigned BuiltinID, ReflectionValue R) {
  bool Result = false;
  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_is_type:
    Result = R.isType();
    return Result;
  case Builtin::BI__builtin_meta_is_type_alias:
    Result = R.isType() && isAlias(R.castAsType());
    return Result;
  case Builtin::BI__builtin_meta_is_namespace:
    Result = R.isNamespace();
    return Result;
  case Builtin::BI__builtin_meta_is_namespace_alias:
    Result = R.isNamespace() && isa<NamespaceAliasDecl>(R.castAsNamespace());
    return Result;
  case Builtin::BI__builtin_meta_is_variable:
    Result = getVariable(R) != nullptr;
    return Result;
  case Builtin::BI__builtin_meta_is_function:
    Result = getFunction(R) != nullptr;
    return Result;
  case Builtin::BI__builtin_meta_is_enumerator:
    Result = R.isDeclaration() && isa<EnumConstantDecl>(R.castAsDeclaration());
    return Result;
  case Builtin::BI__builtin_meta_is_structured_binding:
    Result = R.isDeclaration() && isa<BindingDecl>(R.castAsDeclaration());
    return Result;
  case Builtin::BI__builtin_meta_is_value:
    Result = R.isValue();
    return Result;
  case Builtin::BI__builtin_meta_is_object:
    Result = R.isObject();
    return Result;
  case Builtin::BI__builtin_meta_is_base:
    Result = R.isBaseSpecifier();
    return Result;
  case Builtin::BI__builtin_meta_is_data_member_spec:
    Result = R.isDataMemberSpec();
    return Result;
  default:
    return std::nullopt;
  }
}

/// Templates and specializations: the value of the predicate \p BuiltinID on \p
/// R; nullopt if it is not one of these.
std::optional<bool> isTemplateKind(unsigned BuiltinID, ReflectionValue R) {
  bool Result = false;
  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_is_template:
    Result = getTemplate(R) != nullptr;
    return Result;
  case Builtin::BI__builtin_meta_is_function_template:
    Result = isa_and_present<FunctionTemplateDecl>(getTemplate(R));
    return Result;
  case Builtin::BI__builtin_meta_is_variable_template:
    Result = isa_and_present<VarTemplateDecl>(getTemplate(R));
    return Result;
  case Builtin::BI__builtin_meta_is_class_template:
    Result = isa_and_present<ClassTemplateDecl>(getTemplate(R));
    return Result;
  case Builtin::BI__builtin_meta_is_alias_template:
    Result = isa_and_present<TypeAliasTemplateDecl>(getTemplate(R));
    return Result;
  case Builtin::BI__builtin_meta_is_conversion_function_template:
    Result = isa_and_present<CXXConversionDecl>(getTemplatedFunction(R));
    return Result;
  case Builtin::BI__builtin_meta_is_operator_function_template: {
    const FunctionDecl *FD = getTemplatedFunction(R);
    Result = FD && FD->getOverloadedOperator() != OO_None;
    return Result;
  }
  case Builtin::BI__builtin_meta_is_literal_operator_template: {
    const FunctionDecl *FD = getTemplatedFunction(R);
    Result = FD && FD->getDeclName().getNameKind() ==
                       DeclarationName::CXXLiteralOperatorName;
    return Result;
  }
  case Builtin::BI__builtin_meta_is_constructor_template:
    Result = isa_and_present<CXXConstructorDecl>(getTemplatedFunction(R));
    return Result;
  case Builtin::BI__builtin_meta_is_concept:
    Result = isa_and_present<ConceptDecl>(getTemplate(R));
    return Result;
  case Builtin::BI__builtin_meta_has_template_arguments:
    Result = hasTemplateArguments(R);
    return Result;
  default:
    return std::nullopt;
  }
}

/// Members and data members: the value of the predicate \p BuiltinID on \p R;
/// nullopt if it is not one of these.
std::optional<bool> isMemberKind(unsigned BuiltinID, ReflectionValue R) {
  bool Result = false;
  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_is_class_member: {
    const DeclContext *DC = getMemberScope(R);
    Result = DC && DC->isRecord();
    return Result;
  }
  case Builtin::BI__builtin_meta_is_namespace_member: {
    const DeclContext *DC = getMemberScope(R);
    Result = DC && DC->isFileContext();
    return Result;
  }
  case Builtin::BI__builtin_meta_is_nonstatic_data_member: {
    const FieldDecl *FD = getField(R);
    Result = FD && !FD->isUnnamedBitField();
    return Result;
  }
  case Builtin::BI__builtin_meta_is_static_member: {
    const Decl *D = R.isDeclaration() ? R.castAsDeclaration() : nullptr;
    if (const TemplateDecl *TD = getTemplate(R))
      D = TD->getTemplatedDecl();
    if (const auto *MD = dyn_cast_if_present<CXXMethodDecl>(D))
      Result = MD->isStatic();
    else if (const auto *VD = dyn_cast_if_present<VarDecl>(D))
      Result = VD->isStaticDataMember();
    else
      Result = false;
    return Result;
  }
  case Builtin::BI__builtin_meta_has_default_member_initializer: {
    const FieldDecl *FD = getField(R);
    Result = FD && !FD->isUnnamedBitField() && FD->hasInClassInitializer();
    return Result;
  }
  case Builtin::BI__builtin_meta_is_bit_field:
    if (const FieldDecl *FD = getField(R))
      Result = FD->isBitField();
    else
      Result = R.isDataMemberSpec() &&
               R.castAsDataMemberSpec()->getInfo().BitWidth.has_value();
    return Result;
  case Builtin::BI__builtin_meta_is_mutable_member: {
    const FieldDecl *FD = getField(R);
    Result = FD && !FD->isUnnamedBitField() && FD->isMutable();
    return Result;
  }
  default:
    return std::nullopt;
  }
}

/// Functions: the value of the predicate \p BuiltinID on \p R;
/// nullopt if it is not one of these.
std::optional<bool> isFunctionKind(unsigned BuiltinID, ReflectionValue R) {
  bool Result = false;
  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_is_virtual:
    if (R.isBaseSpecifier())
      Result = R.castAsBaseSpecifier()->getBaseSpecifier()->isVirtual();
    else
      Result = getMethod(R) && getMethod(R)->isVirtual();
    return Result;
  case Builtin::BI__builtin_meta_is_pure_virtual:
    Result = getFunction(R) && getFunction(R)->isPureVirtual();
    return Result;
  case Builtin::BI__builtin_meta_is_override:
    Result = getMethod(R) && getMethod(R)->size_overridden_methods() > 0;
    return Result;
  case Builtin::BI__builtin_meta_is_final:
    if (const CXXMethodDecl *MD = getMethod(R))
      Result = MD->hasAttr<FinalAttr>();
    else if (R.isType() && !isAlias(R.castAsType()))
      Result = R.castAsType()->getAsCXXRecordDecl() &&
               R.castAsType()->getAsCXXRecordDecl()->hasAttr<FinalAttr>();
    else
      Result = false;
    return Result;
  case Builtin::BI__builtin_meta_is_deleted:
    Result = getFunction(R) && getFunction(R)->isDeleted();
    return Result;
  case Builtin::BI__builtin_meta_is_defaulted:
    Result = getFunction(R) && isDefaulted(getFunction(R));
    return Result;
  case Builtin::BI__builtin_meta_is_user_provided:
    // User-declared and not explicitly defaulted or deleted on its first
    // declaration ([dcl.fct.def.default]).
    if (const FunctionDecl *FD = getFunction(R)) {
      FD = FD->getFirstDecl();
      Result = !FD->isImplicit() && !FD->isDeleted() && !FD->isDefaulted();
    } else {
      Result = false;
    }
    return Result;
  case Builtin::BI__builtin_meta_is_user_declared:
    Result = getFunction(R) && !getFunction(R)->getFirstDecl()->isImplicit();
    return Result;
  case Builtin::BI__builtin_meta_is_explicit:
    if (const CXXConstructorDecl *CD = getConstructor(R))
      Result = CD->getExplicitSpecifier().isExplicit();
    else if (const auto *CD =
                 dyn_cast_if_present<CXXConversionDecl>(getFunction(R)))
      Result = CD->getExplicitSpecifier().isExplicit();
    else
      Result = false;
    return Result;
  case Builtin::BI__builtin_meta_is_vararg_function:
    if (const FunctionDecl *FD = getFunction(R))
      Result = FD->isVariadic();
    else
      Result = getFunctionType(R) && getFunctionType(R)->isVariadic();
    return Result;
  case Builtin::BI__builtin_meta_is_conversion_function:
    Result = isa_and_present<CXXConversionDecl>(getFunction(R));
    return Result;
  case Builtin::BI__builtin_meta_is_operator_function:
    Result =
        getFunction(R) && getFunction(R)->getOverloadedOperator() != OO_None;
    return Result;
  case Builtin::BI__builtin_meta_is_literal_operator:
    Result = getFunction(R) && getFunction(R)->getDeclName().getNameKind() ==
                                   DeclarationName::CXXLiteralOperatorName;
    return Result;
  default:
    return std::nullopt;
  }
}

/// Special member functions: the value of the predicate \p BuiltinID on \p R;
/// nullopt if it is not one of these.
std::optional<bool> isSpecialMemberKind(unsigned BuiltinID, ReflectionValue R) {
  bool Result = false;
  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_is_special_member_function:
    Result = getFunction(R) && isSpecialMember(getFunction(R));
    return Result;
  case Builtin::BI__builtin_meta_is_constructor:
    Result = getConstructor(R) != nullptr;
    return Result;
  case Builtin::BI__builtin_meta_is_default_constructor:
    Result = getConstructor(R) && getConstructor(R)->isDefaultConstructor();
    return Result;
  case Builtin::BI__builtin_meta_is_copy_constructor:
    Result = getConstructor(R) && getConstructor(R)->isCopyConstructor();
    return Result;
  case Builtin::BI__builtin_meta_is_move_constructor:
    Result = getConstructor(R) && getConstructor(R)->isMoveConstructor();
    return Result;
  case Builtin::BI__builtin_meta_is_assignment:
    Result =
        getFunction(R) && getFunction(R)->getOverloadedOperator() == OO_Equal;
    return Result;
  case Builtin::BI__builtin_meta_is_copy_assignment:
    Result = getMethod(R) && getMethod(R)->isCopyAssignmentOperator();
    return Result;
  case Builtin::BI__builtin_meta_is_move_assignment:
    Result = getMethod(R) && getMethod(R)->isMoveAssignmentOperator();
    return Result;
  case Builtin::BI__builtin_meta_is_destructor:
    Result = isa_and_present<CXXDestructorDecl>(getFunction(R));
    return Result;
  default:
    return std::nullopt;
  }
}

/// cv- and ref-qualifiers: the value of the predicate \p BuiltinID on \p R;
/// nullopt if it is not one of these.
std::optional<bool> hasQualifiers(const ASTContext &C, unsigned BuiltinID,
                                  ReflectionValue R) {
  bool Result = false;
  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_is_const:
    Result = isConstOrVolatile(C, R, /*Volatile=*/false);
    return Result;
  case Builtin::BI__builtin_meta_is_volatile:
    Result = isConstOrVolatile(C, R, /*Volatile=*/true);
    return Result;
  case Builtin::BI__builtin_meta_is_lvalue_reference_qualified:
    Result = hasRefQualifier(R, RQ_LValue);
    return Result;
  case Builtin::BI__builtin_meta_is_rvalue_reference_qualified:
    Result = hasRefQualifier(R, RQ_RValue);
    return Result;
  default:
    return std::nullopt;
  }
}

/// Storage duration and linkage: the value of the predicate \p BuiltinID on \p
/// R; nullopt if it is not one of these.
std::optional<bool> hasStorageOrLinkage(unsigned BuiltinID, ReflectionValue R) {
  bool Result = false;
  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_has_static_storage_duration:
    Result = hasStorageDuration(R, SD_Static);
    return Result;
  case Builtin::BI__builtin_meta_has_thread_storage_duration:
    Result = hasStorageDuration(R, SD_Thread);
    return Result;
  case Builtin::BI__builtin_meta_has_automatic_storage_duration:
    Result = hasStorageDuration(R, SD_Automatic);
    return Result;
  case Builtin::BI__builtin_meta_has_internal_linkage:
    Result = getLinkage(R) == Linkage::Internal;
    return Result;
  case Builtin::BI__builtin_meta_has_module_linkage:
    Result = getLinkage(R) == Linkage::Module;
    return Result;
  case Builtin::BI__builtin_meta_has_external_linkage:
    Result = getLinkage(R) == Linkage::External ||
             getLinkage(R) == Linkage::UniqueExternal;
    return Result;
  case Builtin::BI__builtin_meta_has_linkage: {
    std::optional<Linkage> L = getLinkage(R);
    Result = L && *L != Linkage::None && *L != Linkage::Invalid;
    return Result;
  }
  case Builtin::BI__builtin_meta_has_c_language_linkage:
    // A variable or function with C language linkage (a function type's
    // language linkage is not part of Clang's types: false).
    if (const FunctionDecl *FD = getFunction(R))
      Result = FD->isExternC();
    else if (const VarDecl *VD = getVariable(R))
      Result = VD->isExternC();
    else
      Result = false;
    return Result;
  default:
    return std::nullopt;
  }
}

/// Extensions: the value of the predicate \p BuiltinID on \p R;
/// nullopt if it is not one of these.
std::optional<bool> isExtensionKind(unsigned BuiltinID, ReflectionValue R) {
  bool Result = false;
  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_is_inline:
    Result = isInline(R);
    return Result;
  case Builtin::BI__builtin_meta_is_macro:
    Result = R.isMacro();
    return Result;
  case Builtin::BI__builtin_meta_is_constexpr:
    if (const FunctionDecl *FD = getFunction(R))
      Result = FD->isConstexpr();
    else if (const VarDecl *VD = getVariable(R))
      Result = VD->isConstexpr();
    else
      Result = false;
    return Result;
  case Builtin::BI__builtin_meta_is_using_declaration:
    Result = R.isUsingDeclaration();
    return Result;
  default:
    return std::nullopt;
  }
}

/// is_immediate_function(r). Whether a specialization escalated is known
/// once its body is instantiated.
bool isImmediateFunction(MetaContext &Ctx, ReflectionValue R) {
  const FunctionDecl *FD = getFunction(R);
  if (!FD)
    return false;
  if (FD->isImmediateEscalating() && FD->isTemplateInstantiation() &&
      !FD->isDefined())
    if (const FunctionDecl *Pattern = FD->getTemplateInstantiationPattern();
        Pattern && Pattern->isDefined())
      if (MetaSema *S = Ctx.getMetaSema())
        S->ensureInstantiated(const_cast<FunctionDecl *>(FD),
                              Ctx.getCallRange());
  return FD->isImmediateFunction();
}

/// Evaluates the predicate \p BuiltinID on \p R into \p Result. Clears
/// \p Handled if \p BuiltinID is not a predicate. Returns false if the
/// evaluation fails (is_noexcept and has_definition can).
bool evaluatePredicate(unsigned BuiltinID, MetaContext &Ctx, ReflectionValue R,
                       bool &Result, bool &Handled) {
  const ASTContext &C = Ctx.getASTContext();
  Handled = true;
  switch (BuiltinID) {
  case Builtin::BI__builtin_meta_is_noexcept:
    return evaluateIsNoexcept(Ctx, R, Result);
  case Builtin::BI__builtin_meta_has_definition:
    return evaluateHasDefinition(Ctx, R, Result);
  case Builtin::BI__builtin_meta_is_immediate_function:
    Result = isImmediateFunction(Ctx, R);
    return true;
  default:
    break;
  }
  if (std::optional<bool> V = isKind(BuiltinID, R)) {
    Result = *V;
    return true;
  }
  if (std::optional<bool> V = isTemplateKind(BuiltinID, R)) {
    Result = *V;
    return true;
  }
  if (std::optional<bool> V = isMemberKind(BuiltinID, R)) {
    Result = *V;
    return true;
  }
  if (std::optional<bool> V = isFunctionKind(BuiltinID, R)) {
    Result = *V;
    return true;
  }
  if (std::optional<bool> V = isSpecialMemberKind(BuiltinID, R)) {
    Result = *V;
    return true;
  }
  if (std::optional<bool> V = hasQualifiers(C, BuiltinID, R)) {
    Result = *V;
    return true;
  }
  if (std::optional<bool> V = hasStorageOrLinkage(BuiltinID, R)) {
    Result = *V;
    return true;
  }
  if (std::optional<bool> V = isExtensionKind(BuiltinID, R)) {
    Result = *V;
    return true;
  }
  Handled = false;
  return false;
}

} // namespace

bool meta::evaluateMetaPredicates(unsigned BuiltinID, MetaContext &Ctx,
                                  ArrayRef<MetaArg> Args, APValue &Result,
                                  bool &Handled) {
  // The groups are tried in turn (MetaDispatch.cpp), so this is asked about
  // builtins of later groups too, which may take no argument or a
  // non-reflection one. Every predicate takes exactly one std::meta::info:
  // anything else is not ours, and Args must not be read as a reflection.
  if (Args.size() != 1 || !Args[0].getValue().isReflection()) {
    Handled = false;
    return false;
  }
  bool Value = false;
  if (!evaluatePredicate(BuiltinID, Ctx, Args[0].getReflection(), Value,
                         Handled))
    return false;
  Result = Ctx.makeBool(Value);
  return true;
}
