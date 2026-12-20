//===--- Reflection.cpp - Representation of reflection values ---*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements ReflectionValue and the uniqued reflection operands.
// Every operation that depends on the reflection kind (equality, profiling,
// printing) lives here, so that an extension kind plugs in at one place.
//
// The canonicalization rules for parameters and templates follow Bloomberg's
// clang-p2996 fork (clang/lib/AST/APValue.cpp, profileReflection; Copyright
// 2024 Bloomberg Finance L.P.).
//
//===----------------------------------------------------------------------===//

#include "clang/AST/Reflection.h"
#include "clang/AST/APValue.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Attr.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/PrettyPrinter.h"
#include "clang/AST/ReflectionPreprocessor.h"
#include "clang/AST/TokenSequence.h"
#include "clang/Basic/IdentifierTable.h"
#include "clang/Basic/Module.h"
#include "clang/Basic/SourceManager.h"

using namespace clang;

StringRef clang::getReflectionKindName(ReflectionKind Kind) {
  switch (Kind) {
  case ReflectionKind::Null:
    return "null";
  case ReflectionKind::Type:
    return "type";
  case ReflectionKind::Declaration:
    return "declaration";
  case ReflectionKind::Template:
    return "template";
  case ReflectionKind::Namespace:
    return "namespace";
  case ReflectionKind::Value:
    return "value";
  case ReflectionKind::Object:
    return "object";
  case ReflectionKind::Parameter:
    return "parameter";
  case ReflectionKind::BaseSpecifier:
    return "base specifier";
  case ReflectionKind::DataMemberSpec:
    return "data member description";
  case ReflectionKind::Annotation:
    return "annotation";
  case ReflectionKind::TokenSequence:
    return "token sequence";
  case ReflectionKind::FunctionBody:
    return "function body";
  case ReflectionKind::ClassDefinition:
    return "class definition";
  case ReflectionKind::BaseDescription:
    return "base description";
  case ReflectionKind::Module:
    return "module";
  case ReflectionKind::Macro:
    return "macro";
  case ReflectionKind::UsingDeclaration:
    return "using-declaration";
  case ReflectionKind::Preprocessor:
    return "preprocessor context";
  }
  llvm_unreachable("unknown reflection kind");
}

//===----------------------------------------------------------------------===//
// Typed constructors and accessors
//===----------------------------------------------------------------------===//

ReflectionValue ReflectionValue::makeType(QualType T) {
  assert(!T.isNull() && "reflection of a null type");
  return ReflectionValue(ReflectionKind::Type, T.getAsOpaquePtr());
}

ReflectionValue ReflectionValue::makeDeclaration(const ValueDecl *D) {
  assert(D && "reflection of a null declaration");
  // A template parameter object (also the result of reflect_constant_string
  // and reflect_constant_array) is an object, not a variable: it is reflected
  // as ReflectionKind::Object with the object as its lvalue base, so that
  // is_object, is_variable, has_identifier, has_parent, object_of and
  // constant_of classify it as [meta.reflection.queries] and
  // [meta.define.static] specify.
  assert(!isa<TemplateParamObjectDecl>(D) &&
         "a template parameter object is reflected as an object");
  return ReflectionValue(ReflectionKind::Declaration, D);
}

ReflectionValue ReflectionValue::makeTemplate(TemplateName Name) {
  assert(!Name.isNull() && "reflection of a null template name");
  return ReflectionValue(ReflectionKind::Template, Name.getAsVoidPointer());
}

ReflectionValue ReflectionValue::makeNamespace(const Decl *D) {
  assert((isa<NamespaceDecl, NamespaceAliasDecl, TranslationUnitDecl>(D)) &&
         "not a namespace");
  return ReflectionValue(ReflectionKind::Namespace, D);
}

ReflectionValue ReflectionValue::makeValue(const ReflectedConstant *C) {
  assert(C && !C->isObject() && "not a value");
  return ReflectionValue(ReflectionKind::Value, C);
}

ReflectionValue ReflectionValue::makeObject(const ReflectedConstant *C) {
  assert(C && C->isObject() && "not an object");
  return ReflectionValue(ReflectionKind::Object, C);
}

ReflectionValue ReflectionValue::makeValue(const ASTContext &Ctx, QualType Type,
                                           const APValue &V) {
  return makeValue(ReflectedConstant::get(Ctx, Type, V, /*IsObject=*/false));
}

ReflectionValue ReflectionValue::makeObject(const ASTContext &Ctx,
                                            QualType Type, const APValue &LV) {
  assert(LV.isLValue() && "an object reflection needs an lvalue");
  return makeObject(ReflectedConstant::get(Ctx, Type, LV, /*IsObject=*/true));
}

ReflectionValue ReflectionValue::makeParameter(const ParmVarDecl *P) {
  assert(P && "reflection of a null parameter");
  return ReflectionValue(ReflectionKind::Parameter, P);
}

ReflectionValue
ReflectionValue::makeBaseSpecifier(const ReflectedBaseSpecifier *B) {
  assert(B && "reflection of a null base specifier");
  return ReflectionValue(ReflectionKind::BaseSpecifier, B);
}

ReflectionValue ReflectionValue::makeBaseSpecifier(const ASTContext &Ctx,
                                                   const CXXRecordDecl *Derived,
                                                   unsigned Index) {
  return makeBaseSpecifier(ReflectedBaseSpecifier::get(Ctx, Derived, Index));
}

ReflectionValue
ReflectionValue::makeDataMemberSpec(const ReflectedDataMemberSpec *S) {
  assert(S && "reflection of a null data member description");
  return ReflectionValue(ReflectionKind::DataMemberSpec, S);
}

ReflectionValue ReflectionValue::makeAnnotation(const ReflectedAnnotation *A) {
  assert(A && "reflection of a null annotation");
  return ReflectionValue(ReflectionKind::Annotation, A);
}

ReflectionValue ReflectionValue::makeAnnotation(const ASTContext &Ctx,
                                                const Decl *Owner,
                                                unsigned Ordinal) {
  return makeAnnotation(ReflectedAnnotation::get(
      Ctx, Owner, ReflectedAnnotation::NoBase, Ordinal));
}

ReflectionValue
ReflectionValue::makeBaseAnnotation(const ASTContext &Ctx,
                                    const CXXRecordDecl *Derived,
                                    unsigned BaseIndex, unsigned Ordinal) {
  return makeAnnotation(
      ReflectedAnnotation::get(Ctx, Derived, BaseIndex, Ordinal));
}

ReflectionValue ReflectionValue::makeTokenSequence(const TokenSequence *TS) {
  assert(TS && "reflection of a null token sequence");
  return ReflectionValue(ReflectionKind::TokenSequence, TS);
}

ReflectionValue ReflectionValue::makeFunctionBody(const Decl *D) {
  assert((isa<FunctionDecl, FunctionTemplateDecl>(D)) &&
         "a function body belongs to a function");
  return ReflectionValue(ReflectionKind::FunctionBody, D);
}

ReflectionValue ReflectionValue::makeClassDefinition(const CXXRecordDecl *RD) {
  assert(RD && "definition of a null class");
  return ReflectionValue(ReflectionKind::ClassDefinition, RD);
}

ReflectionValue
ReflectionValue::makeBaseDescription(const ReflectedBaseDescription *B) {
  assert(B && "reflection of a null base description");
  return ReflectionValue(ReflectionKind::BaseDescription, B);
}

ReflectionValue ReflectionValue::makeModule(const Module *M) {
  assert(M && "reflection of a null module");
  return ReflectionValue(ReflectionKind::Module, M);
}

const Module *ReflectionValue::castAsModule() const {
  assert(isModule() && "not a module reflection");
  return static_cast<const Module *>(Operand);
}

ReflectionValue
ReflectionValue::makePreprocessor(const ReflectedPreprocessorPart *P) {
  assert(P && "reflection of a null preprocessor part");
  return ReflectionValue(ReflectionKind::Preprocessor, P);
}

const ReflectedPreprocessorPart *ReflectionValue::castAsPreprocessor() const {
  assert(isPreprocessor() && "not a preprocessor reflection");
  return static_cast<const ReflectedPreprocessorPart *>(Operand);
}

ReflectionValue ReflectionValue::makeMacro(const FunctionDecl *FD) {
  assert(FD && FD->hasAttr<TIMacroAttr>() && "not a macro declaration");
  return ReflectionValue(ReflectionKind::Macro, FD);
}

const FunctionDecl *ReflectionValue::castAsMacro() const {
  assert(isMacro() && "not a macro reflection");
  return static_cast<const FunctionDecl *>(Operand);
}

ReflectionValue ReflectionValue::makeUsingDeclaration(const BaseUsingDecl *UD) {
  assert(UD && "reflection of a null using-declaration");
  return ReflectionValue(ReflectionKind::UsingDeclaration, UD);
}

const BaseUsingDecl *ReflectionValue::castAsUsingDeclaration() const {
  assert(isUsingDeclaration() && "not a using-declaration reflection");
  return static_cast<const BaseUsingDecl *>(Operand);
}

QualType ReflectionValue::castAsType() const {
  assert(isType() && "not a type reflection");
  return QualType::getFromOpaquePtr(Operand);
}

const ValueDecl *ReflectionValue::castAsDeclaration() const {
  assert(isDeclaration() && "not a declaration reflection");
  return static_cast<const ValueDecl *>(Operand);
}

TemplateName ReflectionValue::castAsTemplate() const {
  assert(isTemplate() && "not a template reflection");
  return TemplateName::getFromVoidPointer(const_cast<void *>(Operand));
}

const Decl *ReflectionValue::castAsNamespace() const {
  assert(isNamespace() && "not a namespace reflection");
  return static_cast<const Decl *>(Operand);
}

const ReflectedConstant *ReflectionValue::castAsConstant() const {
  assert((isValue() || isObject()) && "not a value or object reflection");
  return static_cast<const ReflectedConstant *>(Operand);
}

const ParmVarDecl *ReflectionValue::castAsParameter() const {
  assert(isParameter() && "not a parameter reflection");
  return static_cast<const ParmVarDecl *>(Operand);
}

const ReflectedBaseSpecifier *ReflectionValue::castAsBaseSpecifier() const {
  assert(isBaseSpecifier() && "not a base specifier reflection");
  return static_cast<const ReflectedBaseSpecifier *>(Operand);
}

const ReflectedDataMemberSpec *ReflectionValue::castAsDataMemberSpec() const {
  assert(isDataMemberSpec() && "not a data member description reflection");
  return static_cast<const ReflectedDataMemberSpec *>(Operand);
}

const Attr *ReflectionValue::castAsAnnotation() const {
  return getAnnotationOperand()->getAttr();
}

const ReflectedAnnotation *ReflectionValue::getAnnotationOperand() const {
  assert(isAnnotation() && "not an annotation reflection");
  return static_cast<const ReflectedAnnotation *>(Operand);
}

const TokenSequence *ReflectionValue::castAsTokenSequence() const {
  assert(isTokenSequence() && "not a token sequence reflection");
  return static_cast<const TokenSequence *>(Operand);
}

const Decl *ReflectionValue::castAsFunctionBody() const {
  assert(isFunctionBody() && "not a function body reflection");
  return static_cast<const Decl *>(Operand);
}

const CXXRecordDecl *ReflectionValue::castAsClassDefinition() const {
  assert(isClassDefinition() && "not a class definition reflection");
  return static_cast<const CXXRecordDecl *>(Operand);
}

const ReflectedBaseDescription *ReflectionValue::castAsBaseDescription() const {
  assert(isBaseDescription() && "not a base description reflection");
  return static_cast<const ReflectedBaseDescription *>(Operand);
}

const Decl *ReflectionValue::getDecl() const {
  switch (Kind) {
  case ReflectionKind::Declaration:
    return castAsDeclaration();
  case ReflectionKind::Parameter:
    return castAsParameter();
  case ReflectionKind::Namespace:
    return castAsNamespace();
  case ReflectionKind::Template:
    return castAsTemplate().getAsTemplateDecl();
  case ReflectionKind::Type: {
    QualType T = castAsType();
    if (T.hasLocalQualifiers())
      return nullptr;
    if (const auto *TT = dyn_cast<TypedefType>(T.getTypePtr()))
      return TT->getDecl();
    if (isTypeAliasAsReflectionName(T))
      return nullptr;
    return T->getAsTagDecl();
  }
  case ReflectionKind::Null:
  case ReflectionKind::Value:
  case ReflectionKind::Object:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::Annotation:
  case ReflectionKind::TokenSequence:
  // A body or a definition is not the entity it belongs to.
  case ReflectionKind::FunctionBody:
  case ReflectionKind::ClassDefinition:
  case ReflectionKind::BaseDescription:
  case ReflectionKind::Module:
  case ReflectionKind::UsingDeclaration:
  case ReflectionKind::Macro:
  case ReflectionKind::Preprocessor:
    return nullptr;
  }
  llvm_unreachable("unknown reflection kind");
}

ReflectionValue clang::makeDeclReflection(const ASTContext &Ctx,
                                          const Decl *D) {
  if (isa<NamespaceDecl, NamespaceAliasDecl, TranslationUnitDecl>(D))
    return ReflectionValue::makeNamespace(D);
  if (const auto *TD = dyn_cast<TemplateDecl>(D))
    return ReflectionValue::makeTemplate(
        TemplateName(const_cast<TemplateDecl *>(TD)));
  if (const auto *TD = dyn_cast<TypeDecl>(D)) {
    if (isa<TypedefNameDecl, TagDecl>(TD))
      return ReflectionValue::makeType(Ctx.getTypeDeclType(
          ElaboratedTypeKeyword::None, /*Qualifier=*/std::nullopt, TD));
    return ReflectionValue();
  }
  if (const auto *VD = dyn_cast<ValueDecl>(D))
    return ReflectionValue::makeDeclaration(VD);
  return ReflectionValue();
}

//===----------------------------------------------------------------------===//
// Equality and profiling
//===----------------------------------------------------------------------===//

/// The declaration that identifies a reflected variable, function, ... or
/// parameter: redeclarations of a function share their parameters' identity
/// through the parameters of the first declaration.
static const Decl *getCanonicalDeclOperand(const Decl *D) {
  if (const auto *PVD = dyn_cast<ParmVarDecl>(D)) {
    if (const auto *FD = dyn_cast<FunctionDecl>(PVD->getDeclContext()))
      if (PVD->getFunctionScopeIndex() < FD->getFirstDecl()->getNumParams())
        return FD->getFirstDecl()->getParamDecl(PVD->getFunctionScopeIndex());
    return PVD;
  }
  return D->getCanonicalDecl();
}

static const void *getCanonicalTemplateOperand(TemplateName Name) {
  if (const TemplateDecl *TD = Name.getAsTemplateDecl())
    return TD->getCanonicalDecl();
  return nullptr;
}

/// Profiles the identity of a reflected type: an alias (a typedef or an alias
/// template specialization without local qualifiers) by its declaration or
/// its template and arguments, any other type by its canonical type.
static void profileTypeReflection(llvm::FoldingSetNodeID &ID, QualType QT) {
  if (isTypeAliasAsReflectionName(QT)) {
    ID.AddBoolean(true);
    if (const auto *TDT = dyn_cast<TypedefType>(QT.getTypePtr())) {
      ID.AddPointer(TDT->getDecl()->getCanonicalDecl());
    } else {
      const auto *TST = cast<TemplateSpecializationType>(QT.getTypePtr());
      auto *TD = cast<TypeAliasTemplateDecl>(
          TST->getTemplateName().getAsTemplateDecl()->getCanonicalDecl());
      const ASTContext &Ctx = TD->getASTContext();
      // Alias identity depends on the template and arguments.
      TemplateSpecializationType::Profile(
          ID, ElaboratedTypeKeyword::None, TemplateName(TD),
          TST->template_arguments(), /*Underlying=*/QualType(), Ctx);
    }
    return;
  }

  ID.AddBoolean(false);
  QT.getCanonicalType().Profile(ID);
}

bool ReflectionValue::operator==(const ReflectionValue &RHS) const {
  if (Kind != RHS.Kind)
    return false;
  if (Operand == RHS.Operand)
    return true;

  switch (Kind) {
  case ReflectionKind::Null:
    return true;
  case ReflectionKind::Type: {
    llvm::FoldingSetNodeID L, R;
    profileTypeReflection(L, castAsType());
    profileTypeReflection(R, RHS.castAsType());
    return L == R;
  }
  case ReflectionKind::Declaration:
  case ReflectionKind::Parameter:
  case ReflectionKind::Namespace:
  case ReflectionKind::Macro:
  case ReflectionKind::UsingDeclaration:
  // The body or definition of the same function or class.
  case ReflectionKind::FunctionBody:
  case ReflectionKind::ClassDefinition:
    return getCanonicalDeclOperand(static_cast<const Decl *>(Operand)) ==
           getCanonicalDeclOperand(static_cast<const Decl *>(RHS.Operand));
  case ReflectionKind::Template: {
    const void *L = getCanonicalTemplateOperand(castAsTemplate());
    return L && L == getCanonicalTemplateOperand(RHS.castAsTemplate());
  }
  case ReflectionKind::Value:
  case ReflectionKind::Object:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::BaseDescription:
  case ReflectionKind::Preprocessor:
    // Uniqued nodes.
    return false;
  case ReflectionKind::Module:
    // The same module: an implementation unit has a Module of its own with
    // the name of the interface.
    return castAsModule()->getFullModuleName() ==
           RHS.castAsModule()->getFullModuleName();
  case ReflectionKind::Annotation:
    // Every annotation is distinct.
    return false;
  case ReflectionKind::TokenSequence:
    // Token sequences are equal if their tokens are.
    return castAsTokenSequence()->isIdentical(*RHS.castAsTokenSequence());
  }
  llvm_unreachable("unknown reflection kind");
}

void ReflectionValue::Profile(llvm::FoldingSetNodeID &ID) const {
  ID.AddInteger(static_cast<unsigned>(Kind));
  switch (Kind) {
  case ReflectionKind::Null:
    return;
  case ReflectionKind::Type:
    profileTypeReflection(ID, castAsType());
    return;
  case ReflectionKind::Declaration:
  case ReflectionKind::Parameter:
  case ReflectionKind::Namespace:
  case ReflectionKind::FunctionBody:
  case ReflectionKind::ClassDefinition:
  case ReflectionKind::Macro:
  case ReflectionKind::UsingDeclaration:
    ID.AddPointer(getCanonicalDeclOperand(static_cast<const Decl *>(Operand)));
    return;
  case ReflectionKind::Template: {
    TemplateName Name = castAsTemplate();
    if (const void *TD = getCanonicalTemplateOperand(Name))
      ID.AddPointer(TD);
    else
      ID.AddPointer(Name.getAsVoidPointer());
    return;
  }
  case ReflectionKind::Value:
  case ReflectionKind::Object:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::BaseDescription:
  case ReflectionKind::Annotation:
  case ReflectionKind::Preprocessor:
    ID.AddPointer(Operand);
    return;
  case ReflectionKind::Module:
    ID.AddString(castAsModule()->getFullModuleName());
    return;
  case ReflectionKind::TokenSequence:
    // The tokens, as equality compares them.
    castAsTokenSequence()->Profile(ID);
    return;
  }
  llvm_unreachable("unknown reflection kind");
}

//===----------------------------------------------------------------------===//
// Printing
//===----------------------------------------------------------------------===//

void ReflectionValue::print(llvm::raw_ostream &OS,
                            const ASTContext &Ctx) const {
  print(OS, Ctx.getPrintingPolicy(), &Ctx);
}

/// data_member_spec(^^T, {.name="n", ...}) of the description \p I.
static void printDataMemberSpec(llvm::raw_ostream &OS,
                                const DataMemberSpecInfo &I,
                                const PrintingPolicy &Policy,
                                const ASTContext *Ctx) {
  OS << "data_member_spec(^^";
  I.Type.print(OS, Policy);
  OS << ", {";
  StringRef Sep = "";
  auto Field = [&]() -> llvm::raw_ostream & {
    OS << Sep;
    Sep = ", ";
    return OS;
  };
  if (I.Name)
    Field() << ".name=\"" << I.Name->getName() << '"';
  if (I.Alignment)
    Field() << ".alignment=" << *I.Alignment;
  if (I.BitWidth)
    Field() << ".bit_width=" << *I.BitWidth;
  if (I.NoUniqueAddress)
    Field() << ".no_unique_address=true";
  if (!I.Annotations.empty()) {
    Field() << ".annotations={";
    for (size_t K = 0; K != I.Annotations.size(); ++K) {
      if (K)
        OS << ", ";
      I.Annotations[K].print(OS, Policy, Ctx);
    }
    OS << '}';
  }
  OS << "})";
}

/// define_base(^^B, {.access=..., .is_virtual=...}) of the description \p B.
static void printBaseDescription(llvm::raw_ostream &OS,
                                 const ReflectedBaseDescription *B,
                                 const PrintingPolicy &Policy) {
  OS << "define_base(^^";
  B->getType().print(OS, Policy);
  OS << ", {.access=access_kind::"
     << (B->getAccess() == AS_private     ? "private_"
         : B->getAccess() == AS_protected ? "protected_"
                                          : "public_")
     << ", .is_virtual=" << (B->isVirtual() ? "true" : "false") << "})";
}

void ReflectionValue::print(llvm::raw_ostream &OS, const PrintingPolicy &Policy,
                            const ASTContext *Ctx) const {
  switch (Kind) {
  case ReflectionKind::Null:
    OS << "std::meta::info{}";
    return;
  case ReflectionKind::Type:
    OS << "^^";
    castAsType().print(OS, Policy);
    return;
  case ReflectionKind::Declaration:
  case ReflectionKind::Parameter:
    OS << "^^";
    cast<NamedDecl>(static_cast<const Decl *>(Operand))
        ->printQualifiedName(OS, Policy);
    return;
  case ReflectionKind::Template:
    OS << "^^";
    castAsTemplate().print(OS, Policy, TemplateName::Qualified::AsWritten);
    return;
  case ReflectionKind::Namespace:
    OS << "^^";
    if (const auto *ND = dyn_cast<NamedDecl>(castAsNamespace()))
      ND->printQualifiedName(OS, Policy);
    else
      OS << "::";
    return;
  case ReflectionKind::Value:
  case ReflectionKind::Object: {
    const ReflectedConstant *C = castAsConstant();
    OS << (C->isObject() ? "reflect_object(" : "reflect_constant(");
    C->getValue().printPretty(OS, Policy, C->getType(), Ctx);
    OS << ')';
    return;
  }
  case ReflectionKind::BaseSpecifier: {
    const ReflectedBaseSpecifier *B = castAsBaseSpecifier();
    OS << "bases_of(^^";
    B->getDerived()->printQualifiedName(OS, Policy);
    OS << ")[" << B->getIndex() << ']';
    return;
  }
  case ReflectionKind::DataMemberSpec:
    printDataMemberSpec(OS, castAsDataMemberSpec()->getInfo(), Policy, Ctx);
    return;
  case ReflectionKind::Annotation:
    OS << "(annotation)";
    return;
  case ReflectionKind::TokenSequence:
    OS << "^^{ ";
    if (Ctx)
      castAsTokenSequence()->print(OS, *Ctx);
    else
      castAsTokenSequence()->print(OS);
    OS << (castAsTokenSequence()->empty() ? "}" : " }");
    return;
  case ReflectionKind::FunctionBody:
    OS << "function_body_of(^^";
    cast<NamedDecl>(castAsFunctionBody())->printQualifiedName(OS, Policy);
    OS << ')';
    return;
  case ReflectionKind::ClassDefinition:
    OS << "class_definition_of(^^";
    castAsClassDefinition()->printQualifiedName(OS, Policy);
    OS << ')';
    return;
  case ReflectionKind::BaseDescription:
    printBaseDescription(OS, castAsBaseDescription(), Policy);
    return;
  case ReflectionKind::Module:
    OS << "reflect_module!(" << castAsModule()->getFullModuleName() << ')';
    return;
  case ReflectionKind::Macro:
    OS << "macro ";
    castAsMacro()->printQualifiedName(OS, Policy);
    return;
  case ReflectionKind::UsingDeclaration:
    OS << "using-declaration ";
    castAsUsingDeclaration()->printQualifiedName(OS, Policy);
    return;
  case ReflectionKind::Preprocessor:
    OS << '<'
       << ReflectedPreprocessorPart::getPartName(
              castAsPreprocessor()->getPart())
       << '>';
    return;
  }
  llvm_unreachable("unknown reflection kind");
}

//===----------------------------------------------------------------------===//
// Uniqued operands
//===----------------------------------------------------------------------===//

void ReflectedConstant::Profile(llvm::FoldingSetNodeID &ID) const {
  Profile(ID, Type, *Value, IsObject);
}

void ReflectedConstant::Profile(llvm::FoldingSetNodeID &ID, QualType Type,
                                const APValue &Value, bool IsObject) {
  ID.AddBoolean(IsObject);
  Type.Profile(ID);
  Value.Profile(ID);
}

const ReflectedConstant *ReflectedConstant::get(const ASTContext &Ctx,
                                                QualType Type,
                                                const APValue &Value,
                                                bool IsObject) {
  QualType CanonTy = Ctx.getCanonicalType(Type);
  llvm::FoldingSetNodeID ID;
  Profile(ID, CanonTy, Value, IsObject);
  llvm::FoldingSetInsertToken Token;
  if (ReflectedConstant *N = Ctx.ReflectedConstants.lookup(ID, Token))
    return N;

  auto *Copy = new (Ctx) APValue(Value);
  Ctx.addDestruction(Copy);
  auto *N = new (Ctx) ReflectedConstant(CanonTy, Copy, IsObject);
  Ctx.ReflectedConstants.insert(N, Token);
  return N;
}

const ReflectedAnnotation *ReflectedAnnotation::get(const ASTContext &Ctx,
                                                    const Decl *Owner,
                                                    unsigned BaseIndex,
                                                    unsigned Ordinal) {
  if (BaseIndex != NoBase)
    Owner = cast<CXXRecordDecl>(Owner)->getDefinition();
  assert(Owner && "annotation without a declaration");
  llvm::FoldingSetNodeID ID;
  Profile(ID, Owner, BaseIndex, Ordinal);
  llvm::FoldingSetInsertToken Token;
  if (ReflectedAnnotation *N = Ctx.ReflectedAnnotations.lookup(ID, Token))
    return N;
  auto *N = new (Ctx) ReflectedAnnotation(Owner, BaseIndex, Ordinal);
  Ctx.ReflectedAnnotations.insert(N, Token);
  return N;
}

const Attr *ReflectedAnnotation::getAttr() const {
  unsigned I = 0;
  if (isOnBaseSpecifier()) {
    const auto *RD = cast<CXXRecordDecl>(Owner);
    assert(BaseIndex < RD->getNumBases() && "base index out of range");
    for (const Attr *A : (RD->bases_begin() + BaseIndex)->attrs())
      if (isa<CXX26AnnotationAttr>(A) && I++ == Ordinal)
        return A;
  } else {
    for (const auto *A : Owner->specific_attrs<CXX26AnnotationAttr>())
      if (I++ == Ordinal)
        return A;
  }
  llvm_unreachable("annotation ordinal out of range");
}

const CXXBaseSpecifier *ReflectedBaseSpecifier::getBaseSpecifier() const {
  assert(Index < Derived->getNumBases() && "base index out of range");
  return Derived->bases_begin() + Index;
}

const ReflectedBaseSpecifier *
ReflectedBaseSpecifier::get(const ASTContext &Ctx, const CXXRecordDecl *Derived,
                            unsigned Index) {
  Derived = Derived->getDefinition();
  assert(Derived && Index < Derived->getNumBases() &&
         "base specifier of a class without that base");
  llvm::FoldingSetNodeID ID;
  Profile(ID, Derived, Index);
  llvm::FoldingSetInsertToken Token;
  if (ReflectedBaseSpecifier *N = Ctx.ReflectedBaseSpecifiers.lookup(ID, Token))
    return N;

  auto *N = new (Ctx) ReflectedBaseSpecifier(Derived, Index);
  Ctx.ReflectedBaseSpecifiers.insert(N, Token);
  return N;
}

void ReflectedDataMemberSpec::Profile(llvm::FoldingSetNodeID &ID,
                                      const DataMemberSpecInfo &Info) {
  Info.Type.getCanonicalType().Profile(ID);
  ID.AddPointer(Info.Name);
  ID.AddBoolean(Info.Alignment.has_value());
  if (Info.Alignment)
    ID.AddInteger(*Info.Alignment);
  ID.AddBoolean(Info.BitWidth.has_value());
  if (Info.BitWidth)
    ID.AddInteger(*Info.BitWidth);
  ID.AddBoolean(Info.NoUniqueAddress);
  ID.AddInteger(Info.Annotations.size());
  for (const ReflectionValue &A : Info.Annotations)
    A.Profile(ID);
}

const ReflectedDataMemberSpec *
ReflectedDataMemberSpec::get(const ASTContext &Ctx,
                             const DataMemberSpecInfo &Info) {
  llvm::FoldingSetNodeID ID;
  Profile(ID, Info);
  llvm::FoldingSetInsertToken Token;
  if (ReflectedDataMemberSpec *N =
          Ctx.ReflectedDataMemberSpecs.lookup(ID, Token))
    return N;

  // The node owns a copy of the annotations.
  DataMemberSpecInfo Owned = Info;
  if (!Info.Annotations.empty()) {
    auto *Mem = Ctx.Allocate<ReflectionValue>(Info.Annotations.size());
    std::uninitialized_copy(Info.Annotations.begin(), Info.Annotations.end(),
                            Mem);
    Owned.Annotations = llvm::ArrayRef(Mem, Info.Annotations.size());
  }
  auto *N = new (Ctx) ReflectedDataMemberSpec(Owned);
  Ctx.ReflectedDataMemberSpecs.insert(N, Token);
  return N;
}

const ReflectedBaseDescription *
ReflectedBaseDescription::get(const ASTContext &Ctx, QualType Type,
                              AccessSpecifier Access, bool Virtual) {
  assert(
      (Access == AS_public || Access == AS_protected || Access == AS_private) &&
      "a base has an access");
  QualType CanonTy = Ctx.getCanonicalType(Type).getUnqualifiedType();
  llvm::FoldingSetNodeID ID;
  Profile(ID, CanonTy, Access, Virtual);
  llvm::FoldingSetInsertToken Token;
  if (ReflectedBaseDescription *N =
          Ctx.ReflectedBaseDescriptions.lookup(ID, Token))
    return N;
  auto *N = new (Ctx) ReflectedBaseDescription(CanonTy, Access, Virtual);
  Ctx.ReflectedBaseDescriptions.insert(N, Token);
  return N;
}

//===----------------------------------------------------------------------===//
// Preprocessor contexts
//===----------------------------------------------------------------------===//

PreprocessorDefinitionsSource::~PreprocessorDefinitionsSource() = default;

const ReflectedPreprocessorPart *
ReflectedPreprocessorPart::createLive(const ASTContext &C, PartKind Part,
                                      SourceLocation Point, unsigned Counter) {
  return new (C) ReflectedPreprocessorPart(Part, /*Live=*/true, Point, Counter,
                                           {}, C.takePreprocessorPartSerial());
}

const ReflectedPreprocessorPart *
ReflectedPreprocessorPart::createInputPlace(const ASTContext &C,
                                            unsigned Session, unsigned Offset,
                                            SourceLocation Point) {
  auto *P = new (C)
      ReflectedPreprocessorPart(InputPlace, /*Live=*/true, Point, Offset, {},
                                C.takePreprocessorPartSerial());
  P->InputSession = Session;
  return P;
}

const ReflectedPreprocessorPart *ReflectedPreprocessorPart::createRead(
    const ASTContext &C, PartKind Part, SourceLocation Point, unsigned Counter,
    ArrayRef<Definition> Defs, StringRef PlaceFile, unsigned PlaceLine) {
  Definition *Copy = Defs.empty() ? nullptr : new (C) Definition[Defs.size()];
  for (unsigned I = 0, N = Defs.size(); I != N; ++I)
    Copy[I] = {Defs[I].Name.copy(C), Defs[I].Replacement.copy(C)};
  auto *P = new (C) ReflectedPreprocessorPart(
      Part, /*Live=*/false, Point, Counter,
      ArrayRef<Definition>(Copy, Defs.size()), C.takePreprocessorPartSerial());
  P->PlaceFile = PlaceFile.copy(C);
  P->PlaceLine = PlaceLine;
  return P;
}

std::pair<StringRef, unsigned>
ReflectedPreprocessorPart::getPlace(const ASTContext &C) const {
  assert((Part == Context || Part == EvaluationPlace) && "a place");
  if (!Live)
    return {PlaceFile, PlaceLine};
  const SourceManager &SM = C.getSourceManager();
  PresumedLoc P = SM.getPresumedLoc(SM.getExpansionLoc(Point));
  if (P.isInvalid())
    return {StringRef(), 1};
  return {P.getFilename(), P.getLine()};
}

const ReflectedPreprocessorPart *
ReflectedPreprocessorPart::getPartOf(const ASTContext &C, PartKind Kind) const {
  assert(Part == Context && Kind != Context && "a part of a context");
  const ReflectedPreprocessorPart *&Slot = Parts[Kind - 1];
  if (Slot)
    return Slot;
  if (Live)
    Slot = createLive(C, Kind, Point, Counter);
  else {
    auto *P = new (C) ReflectedPreprocessorPart(
        Kind, /*Live=*/false, Point, Counter,
        Kind == MacroDefinitions ? Defs : ArrayRef<Definition>(),
        C.takePreprocessorPartSerial());
    P->PlaceFile = PlaceFile;
    P->PlaceLine = PlaceLine;
    Slot = P;
  }
  return Slot;
}

ArrayRef<ReflectedPreprocessorPart::Definition>
ReflectedPreprocessorPart::getDefinitions(const ASTContext &C) const {
  assert((Part == Context || Part == MacroDefinitions) &&
         "only a context has macro definitions");
  if (!Live)
    return Defs;
  if (LiveDefs)
    return *LiveDefs;
  SmallVector<Definition, 0> Found;
  if (PreprocessorDefinitionsSource *Source =
          C.getPreprocessorDefinitionsSource())
    Source->getDefinitionsAt(Point, Found);
  Definition *Copy = Found.empty() ? nullptr : new (C) Definition[Found.size()];
  std::copy(Found.begin(), Found.end(), Copy);
  LiveDefs = ArrayRef<Definition>(Copy, Found.size());
  return *LiveDefs;
}

StringRef ReflectedPreprocessorPart::getPartName(PartKind Kind) {
  switch (Kind) {
  case Context:
    return "preprocessor context";
  case MacroDefinitions:
    return "macro definitions";
  case TranslationUnit:
    return "translation unit";
  case EvaluationPlace:
    return "evaluation place";
  case InputPlace:
    return "input place";
  }
  llvm_unreachable("unknown preprocessor part");
}
