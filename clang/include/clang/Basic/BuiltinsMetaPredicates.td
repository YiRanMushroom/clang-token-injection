//===--- BuiltinsMetaPredicates.td - Metafunctions: Predicates -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The predicates on reflections metafunction builtins (G2). Evaluated by
// clang/lib/AST/Meta/MetaPredicates.cpp; calls checked by
// clang/lib/Sema/SemaMetaPredicates.cpp.
//
//===----------------------------------------------------------------------===//

// One builtin per std::meta predicate: bool __builtin_meta_<name>(info).

// What a reflection represents ([meta.reflection.queries]).
def MetaIsType : CXXMetaBuiltin<"is_type", "bool(std::meta::info)", [NoThrow]>;
def MetaIsTypeAlias : CXXMetaBuiltin<"is_type_alias",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsNamespace : CXXMetaBuiltin<"is_namespace",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsNamespaceAlias : CXXMetaBuiltin<"is_namespace_alias",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsVariable : CXXMetaBuiltin<"is_variable",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsFunction : CXXMetaBuiltin<"is_function",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsEnumerator : CXXMetaBuiltin<"is_enumerator",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsStructuredBinding : CXXMetaBuiltin<"is_structured_binding",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsValue : CXXMetaBuiltin<"is_value",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsObject : CXXMetaBuiltin<"is_object",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsBase : CXXMetaBuiltin<"is_base", "bool(std::meta::info)", [NoThrow]>;
def MetaIsDataMemberSpec : CXXMetaBuiltin<"is_data_member_spec",
    "bool(std::meta::info)", [NoThrow]>;

// Templates and specializations.
def MetaIsTemplate : CXXMetaBuiltin<"is_template",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsFunctionTemplate : CXXMetaBuiltin<"is_function_template",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsVariableTemplate : CXXMetaBuiltin<"is_variable_template",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsClassTemplate : CXXMetaBuiltin<"is_class_template",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsAliasTemplate : CXXMetaBuiltin<"is_alias_template",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsConversionFunctionTemplate
    : CXXMetaBuiltin<"is_conversion_function_template", "bool(std::meta::info)",
                     [NoThrow]>;
def MetaIsOperatorFunctionTemplate
    : CXXMetaBuiltin<"is_operator_function_template", "bool(std::meta::info)",
                     [NoThrow]>;
def MetaIsLiteralOperatorTemplate
    : CXXMetaBuiltin<"is_literal_operator_template", "bool(std::meta::info)",
                     [NoThrow]>;
def MetaIsConstructorTemplate : CXXMetaBuiltin<"is_constructor_template",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsConcept : CXXMetaBuiltin<"is_concept",
    "bool(std::meta::info)", [NoThrow]>;
def MetaHasTemplateArguments : CXXMetaBuiltin<"has_template_arguments",
    "bool(std::meta::info)", [NoThrow]>;

// Members and data members.
def MetaIsClassMember : CXXMetaBuiltin<"is_class_member",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsNamespaceMember : CXXMetaBuiltin<"is_namespace_member",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsNonstaticDataMember : CXXMetaBuiltin<"is_nonstatic_data_member",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsStaticMember : CXXMetaBuiltin<"is_static_member",
    "bool(std::meta::info)", [NoThrow]>;
def MetaHasDefaultMemberInitializer
    : CXXMetaBuiltin<"has_default_member_initializer", "bool(std::meta::info)",
                     [NoThrow]>;
def MetaIsBitField : CXXMetaBuiltin<"is_bit_field",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsMutableMember : CXXMetaBuiltin<"is_mutable_member",
    "bool(std::meta::info)", [NoThrow]>;

// Functions and special member functions.
def MetaIsVirtual : CXXMetaBuiltin<"is_virtual",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsPureVirtual : CXXMetaBuiltin<"is_pure_virtual",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsOverride : CXXMetaBuiltin<"is_override",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsFinal : CXXMetaBuiltin<"is_final",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsDeleted : CXXMetaBuiltin<"is_deleted",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsDefaulted : CXXMetaBuiltin<"is_defaulted",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsUserProvided : CXXMetaBuiltin<"is_user_provided",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsUserDeclared : CXXMetaBuiltin<"is_user_declared",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsExplicit : CXXMetaBuiltin<"is_explicit",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsNoexcept : CXXMetaBuiltin<"is_noexcept",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsVarargFunction : CXXMetaBuiltin<"is_vararg_function",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsConversionFunction : CXXMetaBuiltin<"is_conversion_function",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsOperatorFunction : CXXMetaBuiltin<"is_operator_function",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsLiteralOperator : CXXMetaBuiltin<"is_literal_operator",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsSpecialMemberFunction : CXXMetaBuiltin<"is_special_member_function",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsConstructor : CXXMetaBuiltin<"is_constructor",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsDefaultConstructor : CXXMetaBuiltin<"is_default_constructor",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsCopyConstructor : CXXMetaBuiltin<"is_copy_constructor",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsMoveConstructor : CXXMetaBuiltin<"is_move_constructor",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsAssignment : CXXMetaBuiltin<"is_assignment",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsCopyAssignment : CXXMetaBuiltin<"is_copy_assignment",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsMoveAssignment : CXXMetaBuiltin<"is_move_assignment",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsDestructor : CXXMetaBuiltin<"is_destructor",
    "bool(std::meta::info)", [NoThrow]>;

// cv- and ref-qualifiers.
def MetaIsConst : CXXMetaBuiltin<"is_const",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsVolatile : CXXMetaBuiltin<"is_volatile",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsLvalueReferenceQualified
    : CXXMetaBuiltin<"is_lvalue_reference_qualified", "bool(std::meta::info)",
                     [NoThrow]>;
def MetaIsRvalueReferenceQualified
    : CXXMetaBuiltin<"is_rvalue_reference_qualified", "bool(std::meta::info)",
                     [NoThrow]>;

// Storage duration and linkage.
def MetaHasStaticStorageDuration : CXXMetaBuiltin<"has_static_storage_duration",
    "bool(std::meta::info)", [NoThrow]>;
def MetaHasThreadStorageDuration : CXXMetaBuiltin<"has_thread_storage_duration",
    "bool(std::meta::info)", [NoThrow]>;
def MetaHasAutomaticStorageDuration
    : CXXMetaBuiltin<"has_automatic_storage_duration", "bool(std::meta::info)",
                     [NoThrow]>;
def MetaHasInternalLinkage : CXXMetaBuiltin<"has_internal_linkage",
    "bool(std::meta::info)", [NoThrow]>;
def MetaHasModuleLinkage : CXXMetaBuiltin<"has_module_linkage",
    "bool(std::meta::info)", [NoThrow]>;
def MetaHasExternalLinkage : CXXMetaBuiltin<"has_external_linkage",
    "bool(std::meta::info)", [NoThrow]>;
def MetaHasCLanguageLinkage : CXXMetaBuiltin<"has_c_language_linkage",
    "bool(std::meta::info)", [NoThrow]>;
def MetaHasLinkage : CXXMetaBuiltin<"has_linkage",
    "bool(std::meta::info)", [NoThrow]>;

// Project extensions (token injection; the GCC fork's <meta>, which declares
// them with -ftoken-injection): whether the entity is defined where the call
// is evaluated (throws for reflections of things that are not entities with
// definitions), and whether a variable, function or namespace is inline.
def MetaHasDefinition : CXXMetaBuiltin<"has_definition",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsInline : CXXMetaBuiltin<"is_inline",
    "bool(std::meta::info)", [NoThrow]>;
// Whether the reflection is of a macro declaration (recon/spec/behavior.md
// 5.4a: members_of gives them).
def MetaIsMacro : CXXMetaBuiltin<"is_macro",
    "bool(std::meta::info)", [NoThrow]>;
// Spec 16e: a function or variable declared constexpr (or consteval), and a
// function that is immediate (consteval, or escalated, 6a).
def MetaIsConstexpr : CXXMetaBuiltin<"is_constexpr",
    "bool(std::meta::info)", [NoThrow]>;
def MetaIsImmediateFunction : CXXMetaBuiltin<"is_immediate_function",
    "bool(std::meta::info)", [NoThrow]>;
// Whether the reflection is of a using-declaration (recon/spec/behavior.md
// 5.4a: members_of of a namespace gives them).
def MetaIsUsingDeclaration : CXXMetaBuiltin<"is_using_declaration",
    "bool(std::meta::info)", [NoThrow]>;
