/*===---- __meta/types.h - <meta>: types, traits and layout ----------------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * [meta.reflection.queries] (type queries), [meta.reflection.layout],
 * [meta.reflection.traits], on the __builtin_meta_* builtins of
 * clang/include/clang/Basic/BuiltinsMetaTypes.td, working with any standard
 * library (the overloads that take a range of reflections only if it has
 * <initializer_list>, type_order and member_offset's operator<=> only if it
 * has <compare>).
 *
 * The traits that the standard library defines (is_swappable*,
 * is_invocable*, common_type, common_reference, invoke_result,
 * unwrap_reference, unwrap_ref_decay; tuple_size, tuple_element;
 * variant_size, variant_alternative) substitute into the library's trait
 * and exist only if it has <type_traits>, <tuple> and <variant>
 * respectively.
 */

#ifndef __CLANG_META_TYPES_H
#define __CLANG_META_TYPES_H

#include <__meta/core.h>
#include <__meta/substitute.h>

#if __has_include(<initializer_list>)
#include <initializer_list>
#define __CLANG_META_HAS_INITIALIZER_LIST 1
#endif
#if __has_include(<compare>)
#include <compare>
#define __CLANG_META_HAS_COMPARE 1
#endif
#if __has_include(<type_traits>)
#include <type_traits>
#define __CLANG_META_HAS_TYPE_TRAITS 1
#endif
#if __has_include(<tuple>)
#include <tuple>
#define __CLANG_META_HAS_TUPLE 1
#endif
#if __has_include(<variant>)
#include <variant>
#define __CLANG_META_HAS_VARIANT 1
#endif

namespace std {
namespace meta {

namespace __detail {

// The kinds of __builtin_meta_type_trait, in the order of the table Traits in
// clang/lib/AST/Meta/MetaTypes.cpp.
enum class __type_trait : unsigned {
  __k_is_void_type,
  __k_is_null_pointer_type,
  __k_is_integral_type,
  __k_is_floating_point_type,
  __k_is_array_type,
  __k_is_pointer_type,
  __k_is_lvalue_reference_type,
  __k_is_rvalue_reference_type,
  __k_is_member_object_pointer_type,
  __k_is_member_function_pointer_type,
  __k_is_enum_type,
  __k_is_union_type,
  __k_is_class_type,
  __k_is_function_type,
  __k_is_reflection_type,
  __k_is_reference_type,
  __k_is_arithmetic_type,
  __k_is_fundamental_type,
  __k_is_object_type,
  __k_is_scalar_type,
  __k_is_compound_type,
  __k_is_member_pointer_type,
  __k_is_const_type,
  __k_is_volatile_type,
  __k_is_trivially_copyable_type,
  __k_is_standard_layout_type,
  __k_is_empty_type,
  __k_is_polymorphic_type,
  __k_is_abstract_type,
  __k_is_final_type,
  __k_is_aggregate_type,
  __k_is_structural_type,
  __k_is_signed_type,
  __k_is_unsigned_type,
  __k_is_bounded_array_type,
  __k_is_unbounded_array_type,
  __k_is_scoped_enum_type,
  __k_is_constructible_type,
  __k_is_trivially_constructible_type,
  __k_is_nothrow_constructible_type,
  __k_is_assignable_type,
  __k_is_trivially_assignable_type,
  __k_is_nothrow_assignable_type,
  __k_is_destructible_type,
  __k_is_trivially_destructible_type,
  __k_is_nothrow_destructible_type,
  __k_is_implicit_lifetime_type,
  __k_has_virtual_destructor,
  __k_has_unique_object_representations,
  __k_reference_constructs_from_temporary,
  __k_reference_converts_from_temporary,
  __k_is_same_type,
  __k_is_base_of_type,
  __k_is_virtual_base_of_type,
  __k_is_convertible_type,
  __k_is_nothrow_convertible_type,
  __k_is_layout_compatible_type,
  __k_is_pointer_interconvertible_base_of_type,
};

// The kinds of __builtin_meta_type_transform, in the order of the table
// Transforms in clang/lib/AST/Meta/MetaTypes.cpp.
enum class __type_transform : unsigned {
  __k_remove_const,
  __k_remove_volatile,
  __k_remove_cv,
  __k_add_const,
  __k_add_volatile,
  __k_add_cv,
  __k_remove_reference,
  __k_add_lvalue_reference,
  __k_add_rvalue_reference,
  __k_make_signed,
  __k_make_unsigned,
  __k_remove_extent,
  __k_remove_all_extents,
  __k_remove_pointer,
  __k_add_pointer,
  __k_remove_cvref,
  __k_decay,
  __k_underlying_type,
};

consteval bool __trait(__type_trait __k, info __t) {
  info __a[1] = {__t};
  return __builtin_meta_type_trait(static_cast<unsigned>(__k), __a, 1);
}

consteval bool __trait(__type_trait __k, info __t, info __u) {
  info __a[2] = {__t, __u};
  return __builtin_meta_type_trait(static_cast<unsigned>(__k), __a, 2);
}

// Owns the array of the reflections a range-taking trait passes on.
struct __info_buffer {
  info *__p;
  constexpr ~__info_buffer() { delete[] __p; }
};

// The trait __k on __t followed by the reflections of the range __rg.
template <class _Rg>
consteval bool __trait_with(__type_trait __k, info __t, _Rg &&__rg) {
  __SIZE_TYPE__ __n = 1;
  for (info __r : __rg) {
    (void)__r;
    ++__n;
  }
  __info_buffer __b{new info[__n]};
  __b.__p[0] = __t;
  __SIZE_TYPE__ __i = 1;
  for (info __r : __rg)
    __b.__p[__i++] = __r;
  return __builtin_meta_type_trait(static_cast<unsigned>(__k), __b.__p, __n);
}

consteval info __transform(__type_transform __k, info __t) {
  return __builtin_meta_type_transform(static_cast<unsigned>(__k), __t);
}

} // namespace __detail

// [meta.reflection.queries], type queries.

/// \return \c true if \p __r represents a type that is complete from some
/// point in the evaluation context (instantiating a class template
/// specialization if it can be); \c false otherwise.
consteval bool is_complete_type(info __r) {
  return __builtin_meta_is_complete_type(__r);
}

/// \return \c true if \p __r represents a class type that is complete and
/// not being defined, or an enumeration type whose definition is reachable
/// and does not contain the point of evaluation; \c false otherwise.
consteval bool is_enumerable_type(info __r) {
  return __builtin_meta_is_enumerable_type(__r);
}

// Placeholder types.

/// \return \c true if \p __r represents a placeholder type, cv ignored
/// (auto, decltype(auto), a constrained auto); auto& and auto* are a
/// reference and a pointer to one.
consteval bool is_placeholder(info __r) {
  return __builtin_meta_is_placeholder(__r);
}

/// \return \c true if \p __r represents decltype(auto).
consteval bool is_decltype_auto(info __r) {
  return __builtin_meta_is_decltype_auto(__r);
}

// [meta.reflection.layout], reflection layout queries.

/// An offset in a class object: whole bytes and the bits after them.
struct member_offset {
  __PTRDIFF_TYPE__ bytes;
  __PTRDIFF_TYPE__ bits;

  /// The offset in bits.
  constexpr __PTRDIFF_TYPE__ total_bits() const {
    return bytes * __CHAR_BIT__ + bits;
  }

#if defined(__CLANG_META_HAS_COMPARE)
  auto operator<=>(const member_offset &) const = default;
#else
  bool operator==(const member_offset &) const = default;
#endif
};

/// The offset of the subobject of the non-static data member, unnamed
/// bit-field or direct base class relationship \p __r from the beginning of
/// a complete object of its class.
consteval member_offset offset_of(info __r) {
  return {__builtin_meta_offset_of(__r), __builtin_meta_bit_offset_of(__r)};
}

/// The size in bytes of the type \p __r, or of the type of the object,
/// variable, data member or base it reflects (sizeof).
consteval __SIZE_TYPE__ size_of(info __r) {
  return __builtin_meta_size_of(__r);
}

/// The alignment of the type, object, variable, data member or base
/// \p __r (alignof; for a data member, its alignment in its class).
consteval __SIZE_TYPE__ alignment_of(info __r) {
  return __builtin_meta_alignment_of(__r);
}

/// The size in bits of what size_of(\p __r) measures; the width of a
/// bit-field.
consteval __SIZE_TYPE__ bit_size_of(info __r) {
  return __builtin_meta_bit_size_of(__r);
}

// [meta.reflection.traits], type traits: each agrees with the corresponding
// trait of <type_traits> on the type (or type alias) its arguments represent.
// Not a constant expression if an argument does not represent a type, or if
// the trait's preconditions do not hold (an incomplete type, say).

consteval bool is_void_type(info __t) {
  return __detail::__trait(__detail::__type_trait::__k_is_void_type, __t);
}

consteval bool is_null_pointer_type(info __t) {
  return __detail::__trait(
      __detail::__type_trait::__k_is_null_pointer_type, __t);
}

consteval bool is_integral_type(info __t) {
  return __detail::__trait(__detail::__type_trait::__k_is_integral_type, __t);
}

consteval bool is_floating_point_type(info __t) {
  return __detail::__trait(
      __detail::__type_trait::__k_is_floating_point_type, __t);
}

consteval bool is_array_type(info __t) {
  return __detail::__trait(__detail::__type_trait::__k_is_array_type, __t);
}

consteval bool is_pointer_type(info __t) {
  return __detail::__trait(__detail::__type_trait::__k_is_pointer_type, __t);
}

consteval bool is_lvalue_reference_type(info __t) {
  return __detail::__trait(
      __detail::__type_trait::__k_is_lvalue_reference_type, __t);
}

consteval bool is_rvalue_reference_type(info __t) {
  return __detail::__trait(
      __detail::__type_trait::__k_is_rvalue_reference_type, __t);
}

consteval bool is_member_object_pointer_type(info __t) {
  return __detail::__trait(
      __detail::__type_trait::__k_is_member_object_pointer_type, __t);
}

consteval bool is_member_function_pointer_type(info __t) {
  return __detail::__trait(
      __detail::__type_trait::__k_is_member_function_pointer_type, __t);
}

consteval bool is_enum_type(info __t) {
  return __detail::__trait(__detail::__type_trait::__k_is_enum_type, __t);
}

consteval bool is_union_type(info __t) {
  return __detail::__trait(__detail::__type_trait::__k_is_union_type, __t);
}

consteval bool is_class_type(info __t) {
  return __detail::__trait(__detail::__type_trait::__k_is_class_type, __t);
}

consteval bool is_function_type(info __t) {
  return __detail::__trait(__detail::__type_trait::__k_is_function_type, __t);
}

consteval bool is_reflection_type(info __t) {
  return __detail::__trait(__detail::__type_trait::__k_is_reflection_type, __t);
}

consteval bool is_reference_type(info __t) {
  return __detail::__trait(__detail::__type_trait::__k_is_reference_type, __t);
}

consteval bool is_arithmetic_type(info __t) {
  return __detail::__trait(__detail::__type_trait::__k_is_arithmetic_type, __t);
}

consteval bool is_fundamental_type(info __t) {
  return __detail::__trait(
      __detail::__type_trait::__k_is_fundamental_type, __t);
}

consteval bool is_object_type(info __t) {
  return __detail::__trait(__detail::__type_trait::__k_is_object_type, __t);
}

consteval bool is_scalar_type(info __t) {
  return __detail::__trait(__detail::__type_trait::__k_is_scalar_type, __t);
}

consteval bool is_compound_type(info __t) {
  return __detail::__trait(__detail::__type_trait::__k_is_compound_type, __t);
}

consteval bool is_member_pointer_type(info __t) {
  return __detail::__trait(
      __detail::__type_trait::__k_is_member_pointer_type, __t);
}

consteval bool is_const_type(info __t) {
  return __detail::__trait(__detail::__type_trait::__k_is_const_type, __t);
}

consteval bool is_volatile_type(info __t) {
  return __detail::__trait(__detail::__type_trait::__k_is_volatile_type, __t);
}

consteval bool is_trivially_copyable_type(info __t) {
  return __detail::__trait(
      __detail::__type_trait::__k_is_trivially_copyable_type, __t);
}

consteval bool is_standard_layout_type(info __t) {
  return __detail::__trait(
      __detail::__type_trait::__k_is_standard_layout_type, __t);
}

consteval bool is_empty_type(info __t) {
  return __detail::__trait(__detail::__type_trait::__k_is_empty_type, __t);
}

consteval bool is_polymorphic_type(info __t) {
  return __detail::__trait(
      __detail::__type_trait::__k_is_polymorphic_type, __t);
}

consteval bool is_abstract_type(info __t) {
  return __detail::__trait(__detail::__type_trait::__k_is_abstract_type, __t);
}

consteval bool is_final_type(info __t) {
  return __detail::__trait(__detail::__type_trait::__k_is_final_type, __t);
}

consteval bool is_aggregate_type(info __t) {
  return __detail::__trait(__detail::__type_trait::__k_is_aggregate_type, __t);
}

consteval bool is_structural_type(info __t) {
  return __detail::__trait(__detail::__type_trait::__k_is_structural_type, __t);
}

consteval bool is_signed_type(info __t) {
  return __detail::__trait(__detail::__type_trait::__k_is_signed_type, __t);
}

consteval bool is_unsigned_type(info __t) {
  return __detail::__trait(__detail::__type_trait::__k_is_unsigned_type, __t);
}

consteval bool is_bounded_array_type(info __t) {
  return __detail::__trait(
      __detail::__type_trait::__k_is_bounded_array_type, __t);
}

consteval bool is_unbounded_array_type(info __t) {
  return __detail::__trait(
      __detail::__type_trait::__k_is_unbounded_array_type, __t);
}

consteval bool is_scoped_enum_type(info __t) {
  return __detail::__trait(
      __detail::__type_trait::__k_is_scoped_enum_type, __t);
}

#if defined(__CLANG_META_HAS_INITIALIZER_LIST)
template <class _Rg = initializer_list<info>>
consteval bool is_constructible_type(info __t, _Rg &&__args) {
  return __detail::__trait_with(
      __detail::__type_trait::__k_is_constructible_type, __t, __args);
}

template <class _Rg = initializer_list<info>>
consteval bool is_trivially_constructible_type(info __t, _Rg &&__args) {
  return __detail::__trait_with(
      __detail::__type_trait::__k_is_trivially_constructible_type, __t, __args);
}

template <class _Rg = initializer_list<info>>
consteval bool is_nothrow_constructible_type(info __t, _Rg &&__args) {
  return __detail::__trait_with(
      __detail::__type_trait::__k_is_nothrow_constructible_type, __t, __args);
}
#endif

consteval bool is_assignable_type(info __t, info __u) {
  return __detail::__trait(
      __detail::__type_trait::__k_is_assignable_type, __t, __u);
}

consteval bool is_trivially_assignable_type(info __t, info __u) {
  return __detail::__trait(
      __detail::__type_trait::__k_is_trivially_assignable_type, __t, __u);
}

consteval bool is_nothrow_assignable_type(info __t, info __u) {
  return __detail::__trait(
      __detail::__type_trait::__k_is_nothrow_assignable_type, __t, __u);
}

consteval bool is_destructible_type(info __t) {
  return __detail::__trait(
      __detail::__type_trait::__k_is_destructible_type, __t);
}

consteval bool is_trivially_destructible_type(info __t) {
  return __detail::__trait(
      __detail::__type_trait::__k_is_trivially_destructible_type, __t);
}

consteval bool is_nothrow_destructible_type(info __t) {
  return __detail::__trait(
      __detail::__type_trait::__k_is_nothrow_destructible_type, __t);
}

consteval bool is_implicit_lifetime_type(info __t) {
  return __detail::__trait(
      __detail::__type_trait::__k_is_implicit_lifetime_type, __t);
}

consteval bool has_virtual_destructor(info __t) {
  return __detail::__trait(
      __detail::__type_trait::__k_has_virtual_destructor, __t);
}

consteval bool has_unique_object_representations(info __t) {
  return __detail::__trait(
      __detail::__type_trait::__k_has_unique_object_representations, __t);
}

consteval bool reference_constructs_from_temporary(info __t, info __u) {
  return __detail::__trait(
      __detail::__type_trait::__k_reference_constructs_from_temporary,
      __t, __u);
}

consteval bool reference_converts_from_temporary(info __t, info __u) {
  return __detail::__trait(
      __detail::__type_trait::__k_reference_converts_from_temporary, __t, __u);
}

consteval bool is_same_type(info __t, info __u) {
  return __detail::__trait(__detail::__type_trait::__k_is_same_type, __t, __u);
}

consteval bool is_base_of_type(info __t, info __u) {
  return __detail::__trait(
      __detail::__type_trait::__k_is_base_of_type, __t, __u);
}

consteval bool is_virtual_base_of_type(info __t, info __u) {
  return __detail::__trait(
      __detail::__type_trait::__k_is_virtual_base_of_type, __t, __u);
}

consteval bool is_convertible_type(info __t, info __u) {
  return __detail::__trait(
      __detail::__type_trait::__k_is_convertible_type, __t, __u);
}

consteval bool is_nothrow_convertible_type(info __t, info __u) {
  return __detail::__trait(
      __detail::__type_trait::__k_is_nothrow_convertible_type, __t, __u);
}

consteval bool is_layout_compatible_type(info __t, info __u) {
  return __detail::__trait(
      __detail::__type_trait::__k_is_layout_compatible_type, __t, __u);
}

consteval bool is_pointer_interconvertible_base_of_type(info __t, info __u) {
  return __detail::__trait(
      __detail::__type_trait::__k_is_pointer_interconvertible_base_of_type,
      __t, __u);
}

// Type transformations ([meta.trans.cv] ... [meta.trans.other]): the
// reflection of the resulting type, not of an alias of it.

consteval info remove_const(info __t) {
  return __detail::__transform(
      __detail::__type_transform::__k_remove_const, __t);
}

consteval info remove_volatile(info __t) {
  return __detail::__transform(
      __detail::__type_transform::__k_remove_volatile, __t);
}

consteval info remove_cv(info __t) {
  return __detail::__transform(__detail::__type_transform::__k_remove_cv, __t);
}

consteval info add_const(info __t) {
  return __detail::__transform(__detail::__type_transform::__k_add_const, __t);
}

consteval info add_volatile(info __t) {
  return __detail::__transform(
      __detail::__type_transform::__k_add_volatile, __t);
}

consteval info add_cv(info __t) {
  return __detail::__transform(__detail::__type_transform::__k_add_cv, __t);
}

consteval info remove_reference(info __t) {
  return __detail::__transform(
      __detail::__type_transform::__k_remove_reference, __t);
}

consteval info add_lvalue_reference(info __t) {
  return __detail::__transform(
      __detail::__type_transform::__k_add_lvalue_reference, __t);
}

consteval info add_rvalue_reference(info __t) {
  return __detail::__transform(
      __detail::__type_transform::__k_add_rvalue_reference, __t);
}

consteval info make_signed(info __t) {
  return __detail::__transform(
      __detail::__type_transform::__k_make_signed, __t);
}

consteval info make_unsigned(info __t) {
  return __detail::__transform(
      __detail::__type_transform::__k_make_unsigned, __t);
}

consteval info remove_extent(info __t) {
  return __detail::__transform(
      __detail::__type_transform::__k_remove_extent, __t);
}

consteval info remove_all_extents(info __t) {
  return __detail::__transform(
      __detail::__type_transform::__k_remove_all_extents, __t);
}

consteval info remove_pointer(info __t) {
  return __detail::__transform(
      __detail::__type_transform::__k_remove_pointer, __t);
}

consteval info add_pointer(info __t) {
  return __detail::__transform(
      __detail::__type_transform::__k_add_pointer, __t);
}

consteval info remove_cvref(info __t) {
  return __detail::__transform(
      __detail::__type_transform::__k_remove_cvref, __t);
}

consteval info decay(info __t) {
  return __detail::__transform(__detail::__type_transform::__k_decay, __t);
}

consteval info underlying_type(info __t) {
  return __detail::__transform(
      __detail::__type_transform::__k_underlying_type, __t);
}

// The traits defined through others ([meta.unary.prop]).

#if defined(__CLANG_META_HAS_INITIALIZER_LIST)

consteval bool is_default_constructible_type(info __t) {
  return is_constructible_type(__t, initializer_list<info>{});
}
consteval bool is_copy_constructible_type(info __t) {
  return is_constructible_type(__t, {add_lvalue_reference(add_const(__t))});
}
consteval bool is_move_constructible_type(info __t) {
  return is_constructible_type(__t, {add_rvalue_reference(__t)});
}

consteval bool is_trivially_default_constructible_type(info __t) {
  return is_trivially_constructible_type(__t, initializer_list<info>{});
}
consteval bool is_trivially_copy_constructible_type(info __t) {
  return is_trivially_constructible_type(
      __t, {add_lvalue_reference(add_const(__t))});
}
consteval bool is_trivially_move_constructible_type(info __t) {
  return is_trivially_constructible_type(__t, {add_rvalue_reference(__t)});
}

consteval bool is_nothrow_default_constructible_type(info __t) {
  return is_nothrow_constructible_type(__t, initializer_list<info>{});
}
consteval bool is_nothrow_copy_constructible_type(info __t) {
  return is_nothrow_constructible_type(
      __t, {add_lvalue_reference(add_const(__t))});
}
consteval bool is_nothrow_move_constructible_type(info __t) {
  return is_nothrow_constructible_type(__t, {add_rvalue_reference(__t)});
}

#endif // __CLANG_META_HAS_INITIALIZER_LIST

consteval bool is_copy_assignable_type(info __t) {
  return is_assignable_type(add_lvalue_reference(__t),
                             add_lvalue_reference(add_const(__t)));
}
consteval bool is_move_assignable_type(info __t) {
  return is_assignable_type(add_lvalue_reference(__t),
                             add_rvalue_reference(__t));
}

consteval bool is_trivially_copy_assignable_type(info __t) {
  return is_trivially_assignable_type(add_lvalue_reference(__t),
                                      add_lvalue_reference(add_const(__t)));
}
consteval bool is_trivially_move_assignable_type(info __t) {
  return is_trivially_assignable_type(add_lvalue_reference(__t),
                                      add_rvalue_reference(__t));
}

consteval bool is_nothrow_copy_assignable_type(info __t) {
  return is_nothrow_assignable_type(add_lvalue_reference(__t),
                                    add_lvalue_reference(add_const(__t)));
}
consteval bool is_nothrow_move_assignable_type(info __t) {
  return is_nothrow_assignable_type(add_lvalue_reference(__t),
                                    add_rvalue_reference(__t));
}

// [meta.unary.prop.query], type property queries.

/// The number of array dimensions of the type \p __t (0 for a non-array).
consteval __SIZE_TYPE__ rank(info __t) { return __builtin_meta_rank(__t); }

/// The bound of dimension \p __i of the array type \p __t; 0 if it has no
/// such dimension or the bound is unknown.
consteval __SIZE_TYPE__ extent(info __t, unsigned __i = 0) {
  return __builtin_meta_extent(__t, __i);
}

#if defined(__CLANG_META_HAS_COMPARE)
/// The implementation-defined total order of types that std::type_order
/// gives (the order of the mangled names, as __builtin_type_order).
consteval strong_ordering type_order(info __t, info __u) {
  int __o = __builtin_meta_type_order(__t, __u);
  return __o < 0   ? strong_ordering::less
         : __o > 0 ? strong_ordering::greater
                   : strong_ordering::equal;
}
#endif

// The traits that the standard library defines ([meta.reflection.traits]):
// each substitutes its arguments into the library's own trait and reads the
// value (extract) or the type (dealias) of the result. Not a constant
// expression if the substitution fails (no common type, say). Adapted from
// bloomberg/clang-p2996, branch p2996, commit 562409c7942 (libcxx/include/meta:
// is_swappable_with_type ... variant_alternative): on the builtins directly,
// so that they need neither <ranges> nor <vector>.

namespace __detail {

// __templ substituted with __leading[0, __nleading) followed by the
// reflections of the range __rg.
template <class _Rg>
consteval info __substitute_after(info __templ, const info *__leading,
                                  __SIZE_TYPE__ __nleading, _Rg &&__rg) {
  __SIZE_TYPE__ __n = __nleading;
  for (info __r : __rg) {
    (void)__r;
    ++__n;
  }
  __info_buffer __b{new info[__n]};
  for (__SIZE_TYPE__ __i = 0; __i != __nleading; ++__i)
    __b.__p[__i] = __leading[__i];
  __SIZE_TYPE__ __i = __nleading;
  for (info __r : __rg)
    __b.__p[__i++] = __r;
  return __builtin_meta_substitute(__templ, __b.__p, __n);
}

template <__SIZE_TYPE__ _Np>
consteval info __substitute(info __templ, const info (&__args)[_Np]) {
  return __builtin_meta_substitute(__templ, __args, _Np);
}

consteval info __type_result(info __r) { return __builtin_meta_dealias(__r); }

} // namespace __detail

#if defined(__CLANG_META_HAS_TYPE_TRAITS)

consteval bool is_swappable_with_type(info __dst, info __src) {
  return extract<bool>(
      __detail::__substitute(^^::std::is_swappable_with_v, {__dst, __src}));
}

consteval bool is_swappable_type(info __t) {
  return extract<bool>(__detail::__substitute(^^::std::is_swappable_v, {__t}));
}

consteval bool is_nothrow_swappable_with_type(info __dst, info __src) {
  return extract<bool>(__detail::__substitute(
      ^^::std::is_nothrow_swappable_with_v, {__dst, __src}));
}

consteval bool is_nothrow_swappable_type(info __t) {
  return extract<bool>(
      __detail::__substitute(^^::std::is_nothrow_swappable_v, {__t}));
}

consteval info unwrap_reference(info __t) {
  return __detail::__type_result(
      __detail::__substitute(^^::std::unwrap_reference_t, {__t}));
}

consteval info unwrap_ref_decay(info __t) {
  return __detail::__type_result(
      __detail::__substitute(^^::std::unwrap_ref_decay_t, {__t}));
}

#if defined(__CLANG_META_HAS_INITIALIZER_LIST)

template <class _Rg = initializer_list<info>>
consteval bool is_invocable_type(info __t, _Rg &&__args) {
  info __leading[1] = {__t};
  return extract<bool>(__detail::__substitute_after(
      ^^::std::is_invocable_v, __leading, 1, __args));
}

template <class _Rg = initializer_list<info>>
consteval bool is_invocable_r_type(info __r, info __t, _Rg &&__args) {
  info __leading[2] = {__r, __t};
  return extract<bool>(__detail::__substitute_after(
      ^^::std::is_invocable_r_v, __leading, 2, __args));
}

template <class _Rg = initializer_list<info>>
consteval bool is_nothrow_invocable_type(info __t, _Rg &&__args) {
  info __leading[1] = {__t};
  return extract<bool>(__detail::__substitute_after(
      ^^::std::is_nothrow_invocable_v, __leading, 1, __args));
}

template <class _Rg = initializer_list<info>>
consteval bool is_nothrow_invocable_r_type(info __r, info __t, _Rg &&__args) {
  info __leading[2] = {__r, __t};
  return extract<bool>(__detail::__substitute_after(
      ^^::std::is_nothrow_invocable_r_v, __leading, 2, __args));
}

template <class _Rg = initializer_list<info>>
consteval info common_type(_Rg &&__args) {
  return __detail::__type_result(__detail::__substitute_after(
      ^^::std::common_type_t, nullptr, 0, __args));
}

template <class _Rg = initializer_list<info>>
consteval info common_reference(_Rg &&__args) {
  return __detail::__type_result(__detail::__substitute_after(
      ^^::std::common_reference_t, nullptr, 0, __args));
}

template <class _Rg = initializer_list<info>>
consteval info invoke_result(info __t, _Rg &&__args) {
  info __leading[1] = {__t};
  return __detail::__type_result(__detail::__substitute_after(
      ^^::std::invoke_result_t, __leading, 1, __args));
}

#endif // __CLANG_META_HAS_INITIALIZER_LIST

#endif // __CLANG_META_HAS_TYPE_TRAITS

#if defined(__CLANG_META_HAS_TUPLE)

consteval __SIZE_TYPE__ tuple_size(info __t) {
  return extract<__SIZE_TYPE__>(
      __detail::__substitute(^^::std::tuple_size_v, {__t}));
}

consteval info tuple_element(__SIZE_TYPE__ __index, info __t) {
  return __detail::__type_result(__detail::__substitute(
      ^^::std::tuple_element_t,
      {__builtin_meta_reflect_constant(__index), __t}));
}

#endif // __CLANG_META_HAS_TUPLE

#if defined(__CLANG_META_HAS_VARIANT)

consteval __SIZE_TYPE__ variant_size(info __t) {
  return extract<__SIZE_TYPE__>(
      __detail::__substitute(^^::std::variant_size_v, {__t}));
}

consteval info variant_alternative(__SIZE_TYPE__ __index, info __t) {
  return __detail::__type_result(__detail::__substitute(
      ^^::std::variant_alternative_t,
      {__builtin_meta_reflect_constant(__index), __t}));
}

#endif // __CLANG_META_HAS_VARIANT

} // namespace meta
} // namespace std

#undef __CLANG_META_HAS_INITIALIZER_LIST
#undef __CLANG_META_HAS_COMPARE
#undef __CLANG_META_HAS_TYPE_TRAITS
#undef __CLANG_META_HAS_TUPLE
#undef __CLANG_META_HAS_VARIANT

#endif // __CLANG_META_TYPES_H
