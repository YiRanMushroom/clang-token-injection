//===--- Reflection.h - Representation of reflection values -----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file declares the kinds of reflections and ReflectionValue, the value of
// an expression of type std::meta::info.
//
// The list of kinds follows Bloomberg's clang-p2996 fork
// (clang/include/clang/AST/Reflection.h, Copyright 2024 Bloomberg Finance
// L.P.); values, objects, base specifiers and data member descriptions are
// held in nodes uniqued in the ASTContext instead of a reflection depth on
// every APValue.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_REFLECTION_H
#define LLVM_CLANG_AST_REFLECTION_H

#include "clang/AST/TemplateName.h"
#include "clang/AST/TypeBase.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/FoldingSet.h"
#include "llvm/Support/raw_ostream.h"
#include <cstdint>
#include <optional>

namespace clang {

class APValue;
class ASTContext;
class Attr;
class CXXBaseSpecifier;
class CXXRecordDecl;
class Decl;
class IdentifierInfo;
class Module;
class CXXRecordDecl;
class ParmVarDecl;
class BaseUsingDecl;
struct PrintingPolicy;
class ReflectedAnnotation;
class ReflectedBaseDescription;
class ReflectedBaseSpecifier;
class ReflectedConstant;
class ReflectedDataMemberSpec;
class ReflectedPreprocessorPart;
class TokenSequence;
class ValueDecl;

/// The kind of construct a reflection represents.
///
/// The numeric values are part of the serialized AST format: append new
/// standard kinds before the extension kinds only.
enum class ReflectionKind : std::uint8_t {
  /// The null reflection. Operand: none (nullptr).
  Null = 0,

  /// A type or a type alias. Operand: QualType (opaque pointer, qualifiers
  /// included). The type keeps its sugar, so a TypedefType or an alias
  /// TemplateSpecializationType without local qualifiers represents the alias
  /// itself (see isTypeAliasAsReflectionName).
  Type,

  /// A variable, function, enumerator, non-static data member (including
  /// unnamed bit-fields and members of anonymous unions) or structured
  /// binding. Operand: const ValueDecl *.
  Declaration,

  /// A class, function, variable or alias template, or a concept.
  /// Operand: TemplateName (opaque pointer).
  Template,

  /// A namespace, a namespace alias or the global namespace.
  /// Operand: const Decl * (NamespaceDecl, NamespaceAliasDecl or
  /// TranslationUnitDecl).
  Namespace,

  /// A value: the result of a prvalue. Operand: const ReflectedConstant *.
  Value,

  /// An object: the result of a non-function lvalue. Operand:
  /// const ReflectedConstant * whose value is an lvalue designating the
  /// object.
  Object,

  /// A function parameter (P3096), as opposed to the parameter's variable,
  /// which is a Declaration. Operand: const ParmVarDecl *.
  Parameter,

  /// A direct base class relationship. Operand:
  /// const ReflectedBaseSpecifier *.
  BaseSpecifier,

  /// A data member description (std::meta::data_member_spec). Operand:
  /// const ReflectedDataMemberSpec *.
  DataMemberSpec,

  /// An annotation (P3394). Operand: const Attr * (the annotation attribute).
  Annotation,

  // Extension kinds outside C++26. Their operations are provided by the layer
  // that owns the kind (the extension cases in Reflection.cpp).

  /// A token sequence (token injection). Operand: const TokenSequence *.
  /// Never created unless token injection is enabled.
  TokenSequence,

  /// The function-body of a function (token reflections, -ftoken-reflections:
  /// std::meta::function_body_of). Operand: const FunctionDecl *, or the
  /// FunctionTemplateDecl when the template itself was asked. Equal for the
  /// same function; never equal to the function. Every metafunction but the
  /// token reflection queries and display_string_of sees it as it sees a
  /// token sequence (as GCC).
  FunctionBody,

  /// The definition of a class (token reflections: class_definition_of).
  /// Operand: const CXXRecordDecl *, the class asked (for a class template,
  /// its pattern). Otherwise as FunctionBody.
  ClassDefinition,

  /// A base description (token injection: std::meta::define_base), like a
  /// DataMemberSpec a value not attached to any class. Operand:
  /// const ReflectedBaseDescription *. Equal when the type, the access and
  /// the virtualness are; std::meta::add_base takes it, display_string_of
  /// prints it, every other query rejects it (as GCC).
  BaseDescription,

  /// A module (recon/spec/behavior.md 5.2: reflect_module!, current_module).
  /// Operand: const Module * (a named module or a partition). Equal for the
  /// same module.
  Module,

  /// A preprocessor context or one of its parts: its macro definitions, its
  /// translation unit, its evaluation place (recon/spec/behavior.md 3.9).
  /// Operand: const ReflectedPreprocessorPart *
  /// (clang/AST/ReflectionPreprocessor.h). Equal for the same node only.
  Preprocessor,

  /// A macro declaration (recon/spec/behavior.md 3, 5.4a: members_of gives
  /// them). Operand: const FunctionDecl * with a TIMacroAttr, one per
  /// declaration (each overload is one). Equal for the same declaration.
  /// identifier_of, display_string_of (the declaration as written),
  /// is_exported and add_module_export take it; predicates are false for it
  /// and every other query rejects it.
  Macro,

  /// A using-declaration of a namespace (recon/spec/behavior.md 5.4a:
  /// members_of gives them), a using-enum-declaration included. Operand:
  /// const BaseUsingDecl * (a UsingDecl or a UsingEnumDecl). Equal for the
  /// same declaration. identifier_of (the name it introduces; a using enum
  /// has none), display_string_of (the using-declaration in its qualified
  /// form) and add_module_export take it; predicates are false for it and
  /// every other query rejects it.
  UsingDeclaration,

  LastKind = UsingDeclaration
};

/// Whether \p D is exported from its module (std::meta::is_exported,
/// recon/spec/behavior.md 5.4): a namespace-scope declaration attached to a
/// named module and visible to importers (MetaModules.cpp).
bool isExportedEntity(const Decl *D);

/// Returns the name of a reflection kind ("type", "declaration", ...).
StringRef getReflectionKindName(ReflectionKind Kind);

inline llvm::raw_ostream &operator<<(llvm::raw_ostream &OS,
                                     ReflectionKind Kind) {
  return OS << getReflectionKindName(Kind);
}

/// The value of an expression of type std::meta::info: a reflection kind and
/// an operand whose type depends on the kind (see ReflectionKind).
///
/// A ReflectionValue is a plain pair; it owns nothing. Operands that are not
/// AST nodes in their own right (values, objects, base specifiers, data member
/// descriptions) are nodes uniqued in the ASTContext, so they live as long as
/// the AST and equal operands share a node.
///
/// operator== is reflection equality ([expr.eq]), and Profile hashes the same
/// identity: redeclarations of an entity compare equal, an alias differs from
/// what it aliases, values and objects compare equal when their types are the
/// same and the values are template-argument-equivalent.
class ReflectionValue {
  const void *Operand = nullptr;
  ReflectionKind Kind = ReflectionKind::Null;

  ReflectionValue(ReflectionKind Kind, const void *Operand)
      : Operand(Operand), Kind(Kind) {}

public:
  /// Creates the null reflection.
  ReflectionValue() = default;

  /// \name Typed constructors, one per kind.
  /// @{
  static ReflectionValue makeType(QualType T);
  static ReflectionValue makeDeclaration(const ValueDecl *D);
  static ReflectionValue makeTemplate(TemplateName Name);
  /// \p D is a NamespaceDecl, NamespaceAliasDecl or TranslationUnitDecl.
  static ReflectionValue makeNamespace(const Decl *D);
  static ReflectionValue makeValue(const ReflectedConstant *C);
  static ReflectionValue makeObject(const ReflectedConstant *C);
  /// Returns the reflection of the value \p V of type \p Type (uniqued).
  static ReflectionValue makeValue(const ASTContext &Ctx, QualType Type,
                                   const APValue &V);
  /// Returns the reflection of the object that the lvalue \p LV designates;
  /// \p Type is the type of the object (uniqued).
  static ReflectionValue makeObject(const ASTContext &Ctx, QualType Type,
                                    const APValue &LV);
  static ReflectionValue makeParameter(const ParmVarDecl *P);
  static ReflectionValue makeBaseSpecifier(const ReflectedBaseSpecifier *B);
  /// Returns the reflection of the \p Index-th direct base class relationship
  /// of \p Derived (uniqued).
  static ReflectionValue makeBaseSpecifier(const ASTContext &Ctx,
                                           const CXXRecordDecl *Derived,
                                           unsigned Index);
  static ReflectionValue makeDataMemberSpec(const ReflectedDataMemberSpec *S);
  static ReflectionValue makeAnnotation(const ReflectedAnnotation *A);
  /// The \p Ordinal-th annotation written on the declaration \p Owner.
  static ReflectionValue makeAnnotation(const ASTContext &Ctx,
                                        const Decl *Owner, unsigned Ordinal);
  /// The \p Ordinal-th annotation of the \p BaseIndex-th base-specifier of
  /// the class \p Derived.
  static ReflectionValue makeBaseAnnotation(const ASTContext &Ctx,
                                            const CXXRecordDecl *Derived,
                                            unsigned BaseIndex,
                                            unsigned Ordinal);
  static ReflectionValue makeTokenSequence(const TokenSequence *TS);
  /// \p D is a FunctionDecl or a FunctionTemplateDecl.
  static ReflectionValue makeFunctionBody(const Decl *D);
  static ReflectionValue makeClassDefinition(const CXXRecordDecl *RD);
  static ReflectionValue
  makeBaseDescription(const ReflectedBaseDescription *B);
  static ReflectionValue makeModule(const Module *M);
  static ReflectionValue
  makePreprocessor(const ReflectedPreprocessorPart *P);
  static ReflectionValue makeMacro(const FunctionDecl *FD);
  static ReflectionValue makeUsingDeclaration(const BaseUsingDecl *UD);
  /// @}

  /// Do not use this other than to implement serialization and the bytecode
  /// interpreter's storage: pairing an operand with the wrong kind crashes.
  static ReflectionValue CreateUnsafe(ReflectionKind Kind,
                                      const void *Operand) {
    return ReflectionValue(Kind, Operand);
  }

  ReflectionKind getKind() const { return Kind; }
  const void *getOpaqueOperand() const { return Operand; }

  bool isNull() const { return Kind == ReflectionKind::Null; }
  bool isType() const { return Kind == ReflectionKind::Type; }
  bool isDeclaration() const { return Kind == ReflectionKind::Declaration; }
  bool isTemplate() const { return Kind == ReflectionKind::Template; }
  bool isNamespace() const { return Kind == ReflectionKind::Namespace; }
  bool isValue() const { return Kind == ReflectionKind::Value; }
  bool isObject() const { return Kind == ReflectionKind::Object; }
  bool isParameter() const { return Kind == ReflectionKind::Parameter; }
  bool isBaseSpecifier() const {
    return Kind == ReflectionKind::BaseSpecifier;
  }
  bool isDataMemberSpec() const {
    return Kind == ReflectionKind::DataMemberSpec;
  }
  bool isAnnotation() const { return Kind == ReflectionKind::Annotation; }
  bool isTokenSequence() const {
    return Kind == ReflectionKind::TokenSequence;
  }
  bool isFunctionBody() const { return Kind == ReflectionKind::FunctionBody; }
  bool isClassDefinition() const {
    return Kind == ReflectionKind::ClassDefinition;
  }
  bool isBaseDescription() const {
    return Kind == ReflectionKind::BaseDescription;
  }
  bool isModule() const { return Kind == ReflectionKind::Module; }
  bool isPreprocessor() const { return Kind == ReflectionKind::Preprocessor; }
  bool isMacro() const { return Kind == ReflectionKind::Macro; }
  bool isUsingDeclaration() const {
    return Kind == ReflectionKind::UsingDeclaration;
  }

  /// \name Asserting accessors, one per kind.
  /// @{
  QualType castAsType() const;
  const ValueDecl *castAsDeclaration() const;
  TemplateName castAsTemplate() const;
  const Decl *castAsNamespace() const;
  /// The operand of a Value or an Object reflection.
  const ReflectedConstant *castAsConstant() const;
  const ParmVarDecl *castAsParameter() const;
  const ReflectedBaseSpecifier *castAsBaseSpecifier() const;
  const ReflectedDataMemberSpec *castAsDataMemberSpec() const;
  const Attr *castAsAnnotation() const;
  const ReflectedAnnotation *getAnnotationOperand() const;
  const TokenSequence *castAsTokenSequence() const;
  /// The FunctionDecl or FunctionTemplateDecl whose body this is.
  const Decl *castAsFunctionBody() const;
  const CXXRecordDecl *castAsClassDefinition() const;
  const ReflectedBaseDescription *castAsBaseDescription() const;
  const Module *castAsModule() const;
  const ReflectedPreprocessorPart *castAsPreprocessor() const;
  const FunctionDecl *castAsMacro() const;
  const BaseUsingDecl *castAsUsingDeclaration() const;
  /// @}

  /// The declaration of the reflected entity, or null if it has none
  /// (helper H3): the ValueDecl, ParmVarDecl or namespace declaration; the
  /// TemplateDecl of a template; the TypedefNameDecl of a type alias; the
  /// TagDecl of a class or enumeration type without local qualifiers. Alias
  /// template specializations, other types and the remaining kinds give null.
  const Decl *getDecl() const;

  /// Reflection equality; see the class comment.
  bool operator==(const ReflectionValue &RHS) const;
  bool operator!=(const ReflectionValue &RHS) const { return !(*this == RHS); }

  /// Adds the identity of this reflection (kind included) to \p ID.
  void Profile(llvm::FoldingSetNodeID &ID) const;

  /// Prints the reflection as an APValue of type std::meta::info prints:
  /// "std::meta::info{}" for the null reflection, "^^" followed by the
  /// operand for entities, reflect_constant(V) / reflect_object(V) for values
  /// and objects. \p Ctx is used to print values and objects.
  void print(llvm::raw_ostream &OS, const PrintingPolicy &Policy,
             const ASTContext *Ctx = nullptr) const;
  void print(llvm::raw_ostream &OS, const ASTContext &Ctx) const;
};

/// Returns the reflection of the entity that a declaration found by lookup or
/// by member iteration declares (helper H3):
/// - NamespaceDecl, NamespaceAliasDecl, TranslationUnitDecl: Namespace;
/// - TemplateDecl (concepts included): Template;
/// - TypedefNameDecl: the alias (Type, the typedef type);
/// - TagDecl: the class or enumeration type (Type);
/// - other ValueDecls (a ParmVarDecl gives its variable): Declaration.
/// Returns the null reflection for any other declaration.
ReflectionValue makeDeclReflection(const ASTContext &Ctx, const Decl *D);

/// The operand of a Value or Object reflection: a type and a constant value.
/// For an Object, the value is an lvalue designating the object and the type
/// is the type of the object. Uniqued per ASTContext (create with
/// ReflectionValue::makeValue / makeObject).
class ReflectedConstant : public llvm::FoldingSetNode {
  QualType Type;
  const APValue *Value;
  bool IsObject;

  ReflectedConstant(QualType Type, const APValue *Value, bool IsObject)
      : Type(Type), Value(Value), IsObject(IsObject) {}

public:
  /// Returns the unique node for the value or object \p Value of type
  /// \p Type (canonicalized).
  static const ReflectedConstant *get(const ASTContext &Ctx, QualType Type,
                                      const APValue &Value, bool IsObject);

  /// The canonical type of the value or object.
  QualType getType() const { return Type; }
  const APValue &getValue() const { return *Value; }
  bool isObject() const { return IsObject; }

  void Profile(llvm::FoldingSetNodeID &ID) const;
  static void Profile(llvm::FoldingSetNodeID &ID, QualType Type,
                      const APValue &Value, bool IsObject);
};

/// The operand of an Annotation reflection: the \p Ordinal-th annotation
/// (C++26 [dcl.attr.annotation]) written on a declaration, or on the
/// \p BaseIndex-th base-specifier of a class. An annotation is identified by
/// where it is written, not by its attribute object, so that the identity
/// survives AST files (the reader's attribute is a new object) and copies of
/// the attribute. Uniqued per ASTContext.
class ReflectedAnnotation : public llvm::FoldingSetNode {
  const Decl *Owner;
  unsigned BaseIndex;
  unsigned Ordinal;

  ReflectedAnnotation(const Decl *Owner, unsigned BaseIndex, unsigned Ordinal)
      : Owner(Owner), BaseIndex(BaseIndex), Ordinal(Ordinal) {}

public:
  /// BaseIndex of an annotation written on the declaration itself.
  static constexpr unsigned NoBase = ~0u;

  /// Returns the unique node for the \p Ordinal-th annotation of \p Owner
  /// (BaseIndex == NoBase) or of the \p BaseIndex-th base-specifier of the
  /// class \p Owner (its definition).
  static const ReflectedAnnotation *get(const ASTContext &Ctx,
                                        const Decl *Owner, unsigned BaseIndex,
                                        unsigned Ordinal);

  /// The declaration the annotation is written on (for a base-specifier: the
  /// class definition).
  const Decl *getOwner() const { return Owner; }
  bool isOnBaseSpecifier() const { return BaseIndex != NoBase; }
  unsigned getBaseIndex() const { return BaseIndex; }
  /// The position among the annotations written on the owner (or its
  /// base-specifier), in order.
  unsigned getOrdinal() const { return Ordinal; }
  /// The attribute of the annotation.
  const Attr *getAttr() const;

  void Profile(llvm::FoldingSetNodeID &ID) const {
    Profile(ID, Owner, BaseIndex, Ordinal);
  }
  static void Profile(llvm::FoldingSetNodeID &ID, const Decl *Owner,
                      unsigned BaseIndex, unsigned Ordinal) {
    ID.AddPointer(Owner);
    ID.AddInteger(BaseIndex);
    ID.AddInteger(Ordinal);
  }
};

/// The operand of a BaseSpecifier reflection: the \p Index-th direct base
/// class relationship of a class. Uniqued per ASTContext.
class ReflectedBaseSpecifier : public llvm::FoldingSetNode {
  const CXXRecordDecl *Derived;
  unsigned Index;

  ReflectedBaseSpecifier(const CXXRecordDecl *Derived, unsigned Index)
      : Derived(Derived), Index(Index) {}

public:
  /// Returns the unique node for the \p Index-th base-specifier of
  /// \p Derived (a class definition).
  static const ReflectedBaseSpecifier *
  get(const ASTContext &Ctx, const CXXRecordDecl *Derived, unsigned Index);

  /// The class whose base-specifier this is (its definition).
  const CXXRecordDecl *getDerived() const { return Derived; }
  unsigned getIndex() const { return Index; }
  const CXXBaseSpecifier *getBaseSpecifier() const;

  void Profile(llvm::FoldingSetNodeID &ID) const {
    Profile(ID, Derived, Index);
  }
  static void Profile(llvm::FoldingSetNodeID &ID, const CXXRecordDecl *Derived,
                      unsigned Index) {
    ID.AddPointer(Derived);
    ID.AddInteger(Index);
  }
};

/// The contents of a data member description
/// ([meta.reflection.define.aggregate]).
struct DataMemberSpecInfo {
  QualType Type;
  /// Null when the description has no name.
  const IdentifierInfo *Name = nullptr;
  std::optional<uint64_t> Alignment;
  std::optional<uint64_t> BitWidth;
  bool NoUniqueAddress = false;
  /// The underlying constants of the annotations (P3795R2): constant_of(r)
  /// for each r in data_member_options::annotations, reflections of values or
  /// of template parameter objects. Owned by the ASTContext once uniqued.
  llvm::ArrayRef<ReflectionValue> Annotations;
};

/// The operand of a DataMemberSpec reflection. Uniqued per ASTContext.
class ReflectedDataMemberSpec : public llvm::FoldingSetNode {
  DataMemberSpecInfo Info;

  explicit ReflectedDataMemberSpec(const DataMemberSpecInfo &Info)
      : Info(Info) {}

public:
  /// Returns the unique node for \p Info.
  static const ReflectedDataMemberSpec *get(const ASTContext &Ctx,
                                            const DataMemberSpecInfo &Info);

  const DataMemberSpecInfo &getInfo() const { return Info; }

  void Profile(llvm::FoldingSetNodeID &ID) const { Profile(ID, Info); }
  static void Profile(llvm::FoldingSetNodeID &ID,
                      const DataMemberSpecInfo &Info);
};

/// The operand of a BaseDescription reflection (std::meta::define_base): a
/// class type, an access and a virtualness. Uniqued per ASTContext.
class ReflectedBaseDescription : public llvm::FoldingSetNode {
  QualType Type;
  AccessSpecifier Access;
  bool Virtual;

  ReflectedBaseDescription(QualType Type, AccessSpecifier Access, bool Virtual)
      : Type(Type), Access(Access), Virtual(Virtual) {}

public:
  /// Returns the unique node for a base of type \p Type (canonicalized)
  /// with access \p Access (public, protected or private).
  static const ReflectedBaseDescription *get(const ASTContext &Ctx,
                                             QualType Type,
                                             AccessSpecifier Access,
                                             bool Virtual);

  /// The canonical type of the base.
  QualType getType() const { return Type; }
  AccessSpecifier getAccess() const { return Access; }
  bool isVirtual() const { return Virtual; }

  void Profile(llvm::FoldingSetNodeID &ID) const {
    Profile(ID, Type, Access, Virtual);
  }
  static void Profile(llvm::FoldingSetNodeID &ID, QualType Type,
                      AccessSpecifier Access, bool Virtual) {
    Type.Profile(ID);
    ID.AddInteger(static_cast<unsigned>(Access));
    ID.AddBoolean(Virtual);
  }
};

/// [expr.reflect] p5, if a reflect-expression R matches the form
/// ^^reflection-name it is interpreted as such; the identifier is looked up
/// and the representation of R is determined as follows:
/// - if lookup finds a type alias A, R represents the type the underlying
///   entity of A if A was introduced by the declaration of a template
///   parameter; otherwise, R represents A.

/// [expr.reflect] p6, Given reflect-expression R of the form ^^type-id,
/// if type-id is neither a placeholder type nor
/// in the form of nested-name-specifier_opt template_opt simple-template-id
/// then R represents the type denoted by the type-id

// In particular, this means that e.g. '^^const Alias' is reflection of
// a type, not an alias. For example:
//
// using foo = const int;
// ^^int       // Type
// ^^const int // Type
// ^^foo       // Alias
// ^^const foo // Type
bool isTypeAliasAsReflectionName(QualType QT);

} // namespace clang

#endif
