//==--- DiagnosticMetaKinds.td - reflection metafunction diagnostics ------===//
//
// Copyright 2024 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Diagnostics of the C++26 reflection metafunctions. Include
// "clang/Basic/DiagnosticMeta.h" to use them.
//
// The metafunction diagnostics (metafn_*) are copied from bloomberg/clang-p2996, branch p2996, commit 562409c7942,
// clang/include/clang/Basic/DiagnosticMetafnKinds.td, without those of the
// extensions outside C++26 (P3385 attribute reflection, P4033 define_enum,
// P3867 define_encoded_static_string, reflect_invoke); metafn_cannot_annotate
// refers to %0 instead of %1.
//
// Each metafunction group appends its diagnostics in its own section below.
//
//===----------------------------------------------------------------------===//

let Component = "Meta" in {
let CategoryName = "Reflection Issue" in {

//===----------------------------------------------------------------------===//
// Builtin infrastructure (R0).
//===----------------------------------------------------------------------===//

def note_meta_requires_sema : Note<
  "%0 requires semantic analysis and cannot be evaluated here">;
def note_meta_unsupported_by_evaluator : Note<
  "%0 is not supported by the %select{classic|bytecode}1 constant evaluator "
  "yet">;
def note_meta_unsupported_result : Note<
  "a result of type %0 from %1 is not supported by the "
  "%select{classic|bytecode}2 constant evaluator yet">;
def note_meta_not_implemented : Note<"%0 is not implemented yet">;
def note_meta_invalid_array_argument : Note<
  "argument %0 of %1 does not point into an array of at least %2 elements">;
def note_meta_invalid_kind_argument : Note<
  "argument %0 of %1 is not a kind of "
  "%select{type trait|type transformation|member query}2">;
def note_meta_invalid_type_count_argument : Note<
  "argument %0 of %1 is %2, but the trait takes %select{|at least }3%4 "
  "%plural{1:type|:types}4">;
def err_meta_builtin_requires_pointer_argument : Error<
  "argument %0 of %1 must be a pointer, not %2">;

//===----------------------------------------------------------------------===//
// Metafunction diagnostics ported from clang-p2996.
//===----------------------------------------------------------------------===//

// General diagnostics.
def metafn_expected_reflection_of : Note<"expected a reflection of %0">;
def metafn_expected_reflection_of_but_got : Note<
  "expected a reflection of %0, but got %1">;
// R10C: an error <meta> detects itself (__builtin_meta_library_error).
def note_meta_library_error : Note<"%0">;
def metafn_no_associated_property : Note<
  "%0 has no %select{type|parent}1">;
def metafn_cannot_query_property : Note<"cannot query the "
  "%select{type|object|value|size|alignment|parameters|return type|"
           "annotations|attributes}0 of %1">;

// Ranges of entities.
def metafn_cannot_introspect_type : Note<
  "cannot introspect the %select{bases|members|parameters|alignment|size}0 of "
  "%select{an|a|a}1 %select{incomplete|non-class|non-function}1 type">;
def metafn_members_of_enum : Note<"did you mean to use 'enumerators_of'?">;

// Names.
def metafn_name_is_not_identifier : Note<
  "names of "
  "%select{template specializations|constructors|destructors|operators|"
           "conversion functions|constructor templates|operator templates|"
           "conversion function templates|using-enum-declarations}0 are not "
  "identifiers">;
def metafn_inconsistent_name : Note<
  "reflected %0 has inconsistent identifiers between declarations">;
def metafn_name_of_unnamed_singleton: Note<
  "the %select{null reflection|global namespace}0 has no associated identifier">;
def metafn_cannot_have_name : Note<
  "reflection of %0 cannot have an associated identifier">;
def metafn_anonymous_entity : Note<
  "reflected %0 is anonymous and has no associated identifier">;
def metafn_not_an_operator : Note<"%0 is not an operator or operator template">;

// Parents.
def metafn_parent_of_undeclared : Note<
  "cannot query the parent of %0 with no declaration">;
def metafn_parent_of_extern_c : Note<
  "cannot query the parent of %0 with C language linkage">;

// Substitution.
def metafn_cannot_be_arg : Note<
  "a reflection of %0 cannot represent a %select{function|template}1 argument">;
def metafn_undeduced_placeholder : Note<
  "cannot form a reflection of function %0 whose type %1 contains an undeduced "
  "placeholder">;
def note_meta_invalid_template_id : Note<
  "the template arguments do not form a valid template-id for %0">;

// Layout.
def metafn_offset_virtual_base_of_abstract : Note<
  "cannot query the layout of a virtual base class of an abstract class">;

// Accessibility.
def metafn_access_query_class_being_defined : Note<
  "cannot query the access of a member of class %0 currently being defined">;

// Extraction.
def metafn_cannot_extract : Note<
  "cannot extract a %select{value|reference|pointer to member}0 from a "
  "reflection of %1">;
def metafn_extract_type_mismatch : Note<
  "reflected %select{value|object|enum constant|annotation}0 of type %1 cannot "
  "be extracted as a %select{value of|reference to}2 type %3">;
def metafn_extract_entity_type_mismatch : Note<
  "a pointer of type %0 cannot be extracted from a reflection of %1 whose "
  "pointer has type %2">;
def metafn_extract_structured_binding : Note<
  "extraction from a reflection of a structured binding is not allowed">;

// Reflection of expression results.
def metafn_value_not_structural_type : Note<
  "values of non-structural type %0 cannot be represented as reflections">;
def metafn_structural_interface_value : Note<
  "%select{%1 has no usable 'std::meta::structural_interface'|"
  "for a value of type %1, to_structural(from_structural(%2)) is %3, not %2|"
  "the 'display' of the 'std::meta::structural_interface' of %1 does not "
  "give a string|a value of type %1 cannot be a template argument: the "
  "template parameter object exists at run time and may own memory "
  "allocated at compile time (%1 is or contains a 'std::basic_string' or "
  "'std::vector')}0">;
def metafn_result_not_representable : Note<
  "provided %select{value|object}0 cannot be represented by a reflection">;

// Class definition.
def metafn_name_invalid_identifier : Note<
  "provided name '%0' is not a valid identifier">;
def metafn_already_complete_type : Note<"%0 is already a complete type">;
def metafn_duplicate_member_names : Note<
  "cannot produce a class definition with multiple members named '%0'">;
def metafn_injected_decl_non_plainly_consteval : Note<
  "cannot produce an injected declaration from a non-plainly "
  "constant-evaluated context">;

// Annotation injection.
def metafn_cannot_annotate : Note<"cannot attach an annotation to %0">;

//===----------------------------------------------------------------------===//
// Group sections (G1-G6, R5, R7, R8, R12): append below, one section each.
//===----------------------------------------------------------------------===//

//===----------------------------------------------------------------------===//
// G5: types, traits and layout.
//===----------------------------------------------------------------------===//

def note_meta_type_trait_not_applicable : Note<
  "'std::meta::%0' cannot be applied to %1">;

//===----------------------------------------------------------------------===//
// R5: data member descriptions and define_aggregate.
//===----------------------------------------------------------------------===//

def note_meta_data_member_spec_invalid : Note<
  "invalid data member description: %select{"
  "neither a name nor a bit-field width is given|"
  "a bit-field must have integral or enumeration type, not %1|"
  "a bit-field cannot have an alignment|"
  "a bit-field cannot be [[no_unique_address]]|"
  "a bit-field cannot have a negative width|"
  "a bit-field of width zero cannot have a name|"
  "an unnamed bit-field cannot have the cv-qualified type %1|"
  "the alignment %2 is not a positive power of two|"
  "the alignment %2 is less than the alignment %3 of %1|"
  "%1 is neither an object type nor a reference type|"
  "an unnamed bit-field cannot have annotations|"
  "annotation %2 does not have a non-array object type}0">;
def note_meta_name_is_keyword : Note<"provided name '%0' is a keyword">;
def note_meta_define_aggregate_target : Note<
  "%0 cannot be defined by 'define_aggregate': it is %select{not a class type|"
  "a type alias|cv-qualified|being defined}1">;
def note_meta_define_aggregate_incomplete_member : Note<
  "cannot define a data member of incomplete type %0">;
def note_meta_injected_decl_outside_cone : Note<
  "cannot define %0 from this consteval block: the %select{class|function}1 "
  "%2 encloses one of them but not the other">;

//===----------------------------------------------------------------------===//
// P4101 consteval-only values (R11).
//===----------------------------------------------------------------------===//

def err_consteval_only_value_in_variable : Error<
  "%0 is initialized with a consteval-only value but is not declared "
  "constexpr">;
def err_consteval_only_value_outside_immediate_context : Error<
  "consteval-only value outside an immediate function context">;
// %0: ConstevalOnlyKind (clang/AST/ConstevalOnly.h); %1: the entity;
// %2: whether a subobject path follows; %3: the path.
def note_consteval_only_constituent : Note<
  "%select{a reflection|a pointer to the immediate function %1|"
  "a pointer into the immediate object %1|"
  "a reference to the immediate function %1|"
  "a reference to the immediate object %1}0 is a consteval-only value"
  "%select{| (subobject %3)}2">;
def note_consteval_only_immediate_variable : Note<
  "%0 is an immediate variable: its value has a consteval-only constituent">;
def note_immediate_function_reason_consteval_only : Note<
  "%0 is an immediate %select{function|constructor}1 because "
  "%select{its body|the%select{| default}3 initializer of %4}2 "
  "contains an expression with a consteval-only value">;

} // end of CategoryName
} // end of Component "Meta"
