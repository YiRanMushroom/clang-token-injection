/*===---- __meta/predicates.h - <meta>: predicates on reflections ---===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 */

#ifndef __CLANG_META_PREDICATES_H
#define __CLANG_META_PREDICATES_H

#include <__meta/core.h>

namespace std {
namespace meta {

// What a reflection represents ([meta.reflection.queries]).

/// \return \c true if \p __r represents an entity whose underlying entity is a
/// type; \c false otherwise.
consteval bool is_type(info __r) { return __builtin_meta_is_type(__r); }

/// \return \c true if \p __r represents a type alias; \c false otherwise.
consteval bool is_type_alias(info __r) {
  return __builtin_meta_is_type_alias(__r);
}

/// \return \c true if \p __r represents an entity whose underlying entity is a
/// namespace; \c false otherwise.
consteval bool is_namespace(info __r) {
  return __builtin_meta_is_namespace(__r);
}

/// \return \c true if \p __r represents a namespace alias; \c false otherwise.
consteval bool is_namespace_alias(info __r) {
  return __builtin_meta_is_namespace_alias(__r);
}

/// \return \c true if \p __r represents a variable; \c false otherwise.
consteval bool is_variable(info __r) { return __builtin_meta_is_variable(__r); }

/// \return \c true if \p __r represents a function; \c false otherwise.
consteval bool is_function(info __r) { return __builtin_meta_is_function(__r); }

/// \return \c true if \p __r represents an enumerator; \c false otherwise.
consteval bool is_enumerator(info __r) {
  return __builtin_meta_is_enumerator(__r);
}

/// \return \c true if \p __r represents a structured binding; \c false
/// otherwise.
consteval bool is_structured_binding(info __r) {
  return __builtin_meta_is_structured_binding(__r);
}

/// \return \c true if \p __r represents a value; \c false otherwise.
consteval bool is_value(info __r) { return __builtin_meta_is_value(__r); }

/// \return \c true if \p __r represents an object; \c false otherwise.
consteval bool is_object(info __r) { return __builtin_meta_is_object(__r); }

/// \return \c true if \p __r represents a direct base class relationship; \c
/// false otherwise.
consteval bool is_base(info __r) { return __builtin_meta_is_base(__r); }

/// \return \c true if \p __r represents a data member description; \c false
/// otherwise.
consteval bool is_data_member_spec(info __r) {
  return __builtin_meta_is_data_member_spec(__r);
}

// Templates and specializations.

/// \return \c true if \p __r represents a function, class, variable or alias
/// template, or a concept; \c false otherwise.
consteval bool is_template(info __r) { return __builtin_meta_is_template(__r); }

/// \return \c true if \p __r represents a function template; \c false
/// otherwise.
consteval bool is_function_template(info __r) {
  return __builtin_meta_is_function_template(__r);
}

/// \return \c true if \p __r represents a variable template; \c false
/// otherwise.
consteval bool is_variable_template(info __r) {
  return __builtin_meta_is_variable_template(__r);
}

/// \return \c true if \p __r represents a class template; \c false otherwise.
consteval bool is_class_template(info __r) {
  return __builtin_meta_is_class_template(__r);
}

/// \return \c true if \p __r represents an alias template; \c false otherwise.
consteval bool is_alias_template(info __r) {
  return __builtin_meta_is_alias_template(__r);
}

/// \return \c true if \p __r represents a conversion function template; \c
/// false otherwise.
consteval bool is_conversion_function_template(info __r) {
  return __builtin_meta_is_conversion_function_template(__r);
}

/// \return \c true if \p __r represents an operator function template; \c false
/// otherwise.
consteval bool is_operator_function_template(info __r) {
  return __builtin_meta_is_operator_function_template(__r);
}

/// \return \c true if \p __r represents a literal operator template; \c false
/// otherwise.
consteval bool is_literal_operator_template(info __r) {
  return __builtin_meta_is_literal_operator_template(__r);
}

/// \return \c true if \p __r represents a constructor template; \c false
/// otherwise.
consteval bool is_constructor_template(info __r) {
  return __builtin_meta_is_constructor_template(__r);
}

/// \return \c true if \p __r represents a concept; \c false otherwise.
consteval bool is_concept(info __r) { return __builtin_meta_is_concept(__r); }

/// \return \c true if \p __r represents a specialization of a function,
/// variable, class or alias template; \c false otherwise.
consteval bool has_template_arguments(info __r) {
  return __builtin_meta_has_template_arguments(__r);
}

// Members and data members.

/// \return \c true if \p __r represents a class member; \c false otherwise.
consteval bool is_class_member(info __r) {
  return __builtin_meta_is_class_member(__r);
}

/// \return \c true if \p __r represents a namespace member; \c false otherwise.
consteval bool is_namespace_member(info __r) {
  return __builtin_meta_is_namespace_member(__r);
}

/// \return \c true if \p __r represents a non-static data member; \c false
/// otherwise.
consteval bool is_nonstatic_data_member(info __r) {
  return __builtin_meta_is_nonstatic_data_member(__r);
}

/// \return \c true if \p __r represents a static member; \c false otherwise.
consteval bool is_static_member(info __r) {
  return __builtin_meta_is_static_member(__r);
}

/// \return \c true if \p __r represents a non-static data member that has a
/// default member initializer; \c false otherwise.
consteval bool has_default_member_initializer(info __r) {
  return __builtin_meta_has_default_member_initializer(__r);
}

/// \return \c true if \p __r represents a bit-field, or a data member
/// description with a width; \c false otherwise.
consteval bool is_bit_field(info __r) {
  return __builtin_meta_is_bit_field(__r);
}

/// \return \c true if \p __r represents a mutable non-static data member; \c
/// false otherwise.
consteval bool is_mutable_member(info __r) {
  return __builtin_meta_is_mutable_member(__r);
}

// Functions and special member functions.

/// \return \c true if \p __r represents a virtual member function or a direct
/// base class relationship (D, B) where B is a virtual base class of D; \c
/// false otherwise.
consteval bool is_virtual(info __r) { return __builtin_meta_is_virtual(__r); }

/// \return \c true if \p __r represents a pure virtual member function; \c
/// false otherwise.
consteval bool is_pure_virtual(info __r) {
  return __builtin_meta_is_pure_virtual(__r);
}

/// \return \c true if \p __r represents a member function that overrides
/// another member function; \c false otherwise.
consteval bool is_override(info __r) { return __builtin_meta_is_override(__r); }

/// \return \c true if \p __r represents a final class or a final member
/// function; \c false otherwise.
consteval bool is_final(info __r) { return __builtin_meta_is_final(__r); }

/// \return \c true if \p __r represents a deleted function; \c false otherwise.
consteval bool is_deleted(info __r) { return __builtin_meta_is_deleted(__r); }

/// \return \c true if \p __r represents a defaulted function; \c false
/// otherwise.
consteval bool is_defaulted(info __r) {
  return __builtin_meta_is_defaulted(__r);
}

/// \return \c true if \p __r represents a user-provided function; \c false
/// otherwise.
consteval bool is_user_provided(info __r) {
  return __builtin_meta_is_user_provided(__r);
}

/// \return \c true if \p __r represents a user-declared function; \c false
/// otherwise.
consteval bool is_user_declared(info __r) {
  return __builtin_meta_is_user_declared(__r);
}

/// \return \c true if \p __r represents a member function that is declared
/// explicit; \c false otherwise.
consteval bool is_explicit(info __r) { return __builtin_meta_is_explicit(__r); }

/// \return \c true if \p __r represents a noexcept function type or a function
/// with a non-throwing exception specification; \c false otherwise.
consteval bool is_noexcept(info __r) { return __builtin_meta_is_noexcept(__r); }

/// \return \c true if \p __r represents a vararg function or function type; \c
/// false otherwise.
consteval bool is_vararg_function(info __r) {
  return __builtin_meta_is_vararg_function(__r);
}

/// \return \c true if \p __r represents a conversion function; \c false
/// otherwise.
consteval bool is_conversion_function(info __r) {
  return __builtin_meta_is_conversion_function(__r);
}

/// \return \c true if \p __r represents an operator function; \c false
/// otherwise.
consteval bool is_operator_function(info __r) {
  return __builtin_meta_is_operator_function(__r);
}

/// \return \c true if \p __r represents a literal operator; \c false otherwise.
consteval bool is_literal_operator(info __r) {
  return __builtin_meta_is_literal_operator(__r);
}

/// \return \c true if \p __r represents a special member function; \c false
/// otherwise.
consteval bool is_special_member_function(info __r) {
  return __builtin_meta_is_special_member_function(__r);
}

/// \return \c true if \p __r represents a constructor; \c false otherwise.
consteval bool is_constructor(info __r) {
  return __builtin_meta_is_constructor(__r);
}

/// \return \c true if \p __r represents a default constructor; \c false
/// otherwise.
consteval bool is_default_constructor(info __r) {
  return __builtin_meta_is_default_constructor(__r);
}

/// \return \c true if \p __r represents a copy constructor; \c false otherwise.
consteval bool is_copy_constructor(info __r) {
  return __builtin_meta_is_copy_constructor(__r);
}

/// \return \c true if \p __r represents a move constructor; \c false otherwise.
consteval bool is_move_constructor(info __r) {
  return __builtin_meta_is_move_constructor(__r);
}

/// \return \c true if \p __r represents an assignment operator; \c false
/// otherwise.
consteval bool is_assignment(info __r) {
  return __builtin_meta_is_assignment(__r);
}

/// \return \c true if \p __r represents a copy assignment operator; \c false
/// otherwise.
consteval bool is_copy_assignment(info __r) {
  return __builtin_meta_is_copy_assignment(__r);
}

/// \return \c true if \p __r represents a move assignment operator; \c false
/// otherwise.
consteval bool is_move_assignment(info __r) {
  return __builtin_meta_is_move_assignment(__r);
}

/// \return \c true if \p __r represents a destructor; \c false otherwise.
consteval bool is_destructor(info __r) {
  return __builtin_meta_is_destructor(__r);
}

// cv- and ref-qualifiers.

/// \return \c true if T is a const type or a const-qualified function type,
/// where T is type_of(\p __r) if \p __r has a type and dealias(\p __r)
/// otherwise; \c false otherwise.
consteval bool is_const(info __r) { return __builtin_meta_is_const(__r); }

/// \return \c true if T is a volatile type or a volatile-qualified function
/// type, where T is type_of(\p __r) if \p __r has a type and dealias(\p __r)
/// otherwise; \c false otherwise.
consteval bool is_volatile(info __r) { return __builtin_meta_is_volatile(__r); }

/// \return \c true if \p __r represents a function or function type with an
/// lvalue ref-qualifier; \c false otherwise.
consteval bool is_lvalue_reference_qualified(info __r) {
  return __builtin_meta_is_lvalue_reference_qualified(__r);
}

/// \return \c true if \p __r represents a function or function type with an
/// rvalue ref-qualifier; \c false otherwise.
consteval bool is_rvalue_reference_qualified(info __r) {
  return __builtin_meta_is_rvalue_reference_qualified(__r);
}

// Storage duration and linkage.

/// \return \c true if \p __r represents an object or variable with static
/// storage duration; \c false otherwise.
consteval bool has_static_storage_duration(info __r) {
  return __builtin_meta_has_static_storage_duration(__r);
}

/// \return \c true if \p __r represents a variable with thread storage
/// duration; \c false otherwise.
consteval bool has_thread_storage_duration(info __r) {
  return __builtin_meta_has_thread_storage_duration(__r);
}

/// \return \c true if \p __r represents a variable with automatic storage
/// duration; \c false otherwise.
consteval bool has_automatic_storage_duration(info __r) {
  return __builtin_meta_has_automatic_storage_duration(__r);
}

/// \return \c true if \p __r represents a variable, function, type, template or
/// namespace whose name has internal linkage; \c false otherwise.
consteval bool has_internal_linkage(info __r) {
  return __builtin_meta_has_internal_linkage(__r);
}

/// \return \c true if \p __r represents a variable, function, type, template or
/// namespace whose name has module linkage; \c false otherwise.
consteval bool has_module_linkage(info __r) {
  return __builtin_meta_has_module_linkage(__r);
}

/// \return \c true if \p __r represents a variable, function, type, template or
/// namespace whose name has external linkage; \c false otherwise.
consteval bool has_external_linkage(info __r) {
  return __builtin_meta_has_external_linkage(__r);
}

/// \return \c true if \p __r represents a variable or function with C language
/// linkage; \c false otherwise.
consteval bool has_c_language_linkage(info __r) {
  return __builtin_meta_has_c_language_linkage(__r);
}

/// \return \c true if \p __r represents a variable, function, type, template or
/// namespace whose name has linkage; \c false otherwise.
consteval bool has_linkage(info __r) { return __builtin_meta_has_linkage(__r); }

// Reflection queries the fork adds (recon/spec/behavior.md 16e).

/// \return \c true if \p __r represents a function or a variable declared
/// \c constexpr (or a function declared \c consteval).
consteval bool is_constexpr(info __r) {
  return __builtin_meta_is_constexpr(__r);
}

/// \return \c true if \p __r represents an immediate function: declared
/// \c consteval, or a \c constexpr function that became immediate.
consteval bool is_immediate_function(info __r) {
  return __builtin_meta_is_immediate_function(__r);
}

/// \return \c true if \p __r represents a variable, function, class or
/// enumeration with a name for the linker: one not local to its translation
/// unit.
consteval bool has_linkage_name(info __r) {
  return __builtin_meta_has_linkage_name(__r);
}

#if defined(__cpp_impl_token_injection)
// Token injection extensions (the GCC fork's <meta>).

/// \return \c true if the entity \p __r represents is defined where the call
/// is evaluated: a function (also deleted or defaulted; a member function
/// defined in its class from its declaration on), a variable or static data
/// member (the declaration seen so far is a definition), a class or
/// enumeration (complete; not while it is being defined), a template or
/// specialization (the template it would be instantiated from is defined);
/// aliases, namespaces, concepts, non-static data members and enumerators
/// always are. Throws for other reflections.
consteval bool has_definition(info __r) {
  return __builtin_meta_has_definition(__r);
}

/// \return \c true if \p __r represents an inline variable, an inline function
/// (also implicitly inline) or an inline namespace; a variable or function
/// template by its pattern; \c false otherwise.
consteval bool is_inline(info __r) { return __builtin_meta_is_inline(__r); }

/// \return \c true if \p __r represents a macro declaration
/// (recon/spec/behavior.md 5.4a; members_of gives them); \c false otherwise.
consteval bool is_macro(info __r) { return __builtin_meta_is_macro(__r); }

/// \return \c true if \p __r represents a using-declaration
/// (recon/spec/behavior.md 5.4a; members_of of a namespace gives them);
/// \c false otherwise.
consteval bool is_using_declaration(info __r) {
  return __builtin_meta_is_using_declaration(__r);
}
#endif

} // namespace meta
} // namespace std

#endif // __CLANG_META_PREDICATES_H
