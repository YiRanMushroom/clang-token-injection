// G5 type traits: every std::meta trait that Sema evaluates agrees with the
// corresponding clang type trait, on a set of complete types (generated from
// the table Traits of clang/lib/AST/Meta/MetaTypes.cpp).

// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify -I %S/Inputs %s -fexperimental-new-constant-interpreter
// expected-no-diagnostics

#include <meta>

using namespace std::meta;

struct Empty {};
struct Agg { int a; double b; };
struct Poly { virtual ~Poly(); };
struct Abstract { virtual void f() = 0; };
struct Final final { int x; };
struct NonTrivial { NonTrivial(); NonTrivial(const NonTrivial &); ~NonTrivial(); };
struct Derived : Poly {};
struct VDerived : virtual Empty {};
struct Ctor { Ctor(int, long); };
struct Conv { operator int() const; };
union U { int i; float f; };
enum E { e0 };
enum class EC : short { a };
using Alias = const int;
using Fn = int(int);
using MemObj = int Agg::*;
using MemFn = void (Poly::*)();

template <class T> consteval bool unary() {
  constexpr info r = ^^T;
  static_assert(is_void_type(r) == __is_void(T));
  static_assert(is_integral_type(r) == __is_integral(T));
  static_assert(is_floating_point_type(r) == __is_floating_point(T));
  static_assert(is_array_type(r) == __is_array(T));
  static_assert(is_pointer_type(r) == __is_pointer(T));
  static_assert(is_lvalue_reference_type(r) == __is_lvalue_reference(T));
  static_assert(is_rvalue_reference_type(r) == __is_rvalue_reference(T));
  static_assert(is_member_object_pointer_type(r) == __is_member_object_pointer(T));
  static_assert(is_member_function_pointer_type(r) == __is_member_function_pointer(T));
  static_assert(is_enum_type(r) == __is_enum(T));
  static_assert(is_union_type(r) == __is_union(T));
  static_assert(is_class_type(r) == __is_class(T));
  static_assert(is_function_type(r) == __is_function(T));
  static_assert(is_reference_type(r) == __is_reference(T));
  static_assert(is_arithmetic_type(r) == __is_arithmetic(T));
  static_assert(is_fundamental_type(r) == __is_fundamental(T));
  static_assert(is_object_type(r) == __is_object(T));
  static_assert(is_scalar_type(r) == __is_scalar(T));
  static_assert(is_compound_type(r) == __is_compound(T));
  static_assert(is_member_pointer_type(r) == __is_member_pointer(T));
  static_assert(is_const_type(r) == __is_const(T));
  static_assert(is_volatile_type(r) == __is_volatile(T));
  static_assert(is_trivially_copyable_type(r) == __is_trivially_copyable(T));
  static_assert(is_standard_layout_type(r) == __is_standard_layout(T));
  static_assert(is_empty_type(r) == __is_empty(T));
  static_assert(is_polymorphic_type(r) == __is_polymorphic(T));
  static_assert(is_abstract_type(r) == __is_abstract(T));
  static_assert(is_final_type(r) == __is_final(T));
  static_assert(is_aggregate_type(r) == __is_aggregate(T));
  static_assert(is_signed_type(r) == __is_signed(T));
  static_assert(is_unsigned_type(r) == __is_unsigned(T));
  static_assert(is_bounded_array_type(r) == __is_bounded_array(T));
  static_assert(is_unbounded_array_type(r) == __is_unbounded_array(T));
  static_assert(is_scoped_enum_type(r) == __is_scoped_enum(T));
  static_assert(is_destructible_type(r) == __is_destructible(T));
  static_assert(is_trivially_destructible_type(r) == __is_trivially_destructible(T));
  static_assert(is_nothrow_destructible_type(r) == __is_nothrow_destructible(T));
  static_assert(is_implicit_lifetime_type(r) == __builtin_is_implicit_lifetime(T));
  static_assert(has_virtual_destructor(r) == __has_virtual_destructor(T));
  static_assert(has_unique_object_representations(r) == __has_unique_object_representations(T));
  return true;
}

template <class T, class U> consteval bool binary() {
  constexpr info r = ^^T, s = ^^U;
  static_assert(is_assignable_type(r, s) == __is_assignable(T, U));
  static_assert(is_trivially_assignable_type(r, s) == __is_trivially_assignable(T, U));
  static_assert(is_nothrow_assignable_type(r, s) == __is_nothrow_assignable(T, U));
  static_assert(reference_constructs_from_temporary(r, s) == __reference_constructs_from_temporary(T, U));
  static_assert(reference_converts_from_temporary(r, s) == __reference_converts_from_temporary(T, U));
  static_assert(is_same_type(r, s) == __is_same(T, U));
  static_assert(is_base_of_type(r, s) == __is_base_of(T, U));
  static_assert(is_virtual_base_of_type(r, s) == __builtin_is_virtual_base_of(T, U));
  static_assert(is_convertible_type(r, s) == __is_convertible(T, U));
  static_assert(is_nothrow_convertible_type(r, s) == __is_nothrow_convertible(T, U));
  static_assert(is_layout_compatible_type(r, s) == __is_layout_compatible(T, U));
  static_assert(is_pointer_interconvertible_base_of_type(r, s) == __is_pointer_interconvertible_base_of(T, U));
  static_assert(is_constructible_type(r, {s}) == __is_constructible(T, U));
  static_assert(is_trivially_constructible_type(r, {s}) == __is_trivially_constructible(T, U));
  static_assert(is_nothrow_constructible_type(r, {s}) == __is_nothrow_constructible(T, U));
  return true;
}

template <class... T> consteval bool unaryAll() { return (unary<T>() && ...); }

static_assert(unaryAll<int, const int, volatile long, unsigned char, bool, float, double, decltype(nullptr), int *, const char *, int &, int &&, int[3], Empty, Agg, Poly, Abstract, Final, NonTrivial, Derived, VDerived, Ctor, Conv, U, E, EC, Alias, MemObj, MemFn, info, const info>());

// Traits that take no complete type (void, functions, unbounded arrays).
static_assert(is_void_type(^^void) == __is_void(void));
static_assert(is_void_type(^^Fn) == __is_void(Fn));
static_assert(is_void_type(^^int[]) == __is_void(int[]));
static_assert(is_array_type(^^void) == __is_array(void));
static_assert(is_array_type(^^Fn) == __is_array(Fn));
static_assert(is_array_type(^^int[]) == __is_array(int[]));
static_assert(is_function_type(^^void) == __is_function(void));
static_assert(is_function_type(^^Fn) == __is_function(Fn));
static_assert(is_function_type(^^int[]) == __is_function(int[]));
static_assert(is_reference_type(^^void) == __is_reference(void));
static_assert(is_reference_type(^^Fn) == __is_reference(Fn));
static_assert(is_reference_type(^^int[]) == __is_reference(int[]));
static_assert(is_fundamental_type(^^void) == __is_fundamental(void));
static_assert(is_fundamental_type(^^Fn) == __is_fundamental(Fn));
static_assert(is_fundamental_type(^^int[]) == __is_fundamental(int[]));
static_assert(is_object_type(^^void) == __is_object(void));
static_assert(is_object_type(^^Fn) == __is_object(Fn));
static_assert(is_object_type(^^int[]) == __is_object(int[]));
static_assert(is_scalar_type(^^void) == __is_scalar(void));
static_assert(is_scalar_type(^^Fn) == __is_scalar(Fn));
static_assert(is_scalar_type(^^int[]) == __is_scalar(int[]));
static_assert(is_compound_type(^^void) == __is_compound(void));
static_assert(is_compound_type(^^Fn) == __is_compound(Fn));
static_assert(is_compound_type(^^int[]) == __is_compound(int[]));
static_assert(is_const_type(^^void) == __is_const(void));
static_assert(is_const_type(^^Fn) == __is_const(Fn));
static_assert(is_const_type(^^int[]) == __is_const(int[]));
static_assert(is_bounded_array_type(^^void) == __is_bounded_array(void));
static_assert(is_bounded_array_type(^^Fn) == __is_bounded_array(Fn));
static_assert(is_bounded_array_type(^^int[]) == __is_bounded_array(int[]));
static_assert(is_unbounded_array_type(^^void) == __is_unbounded_array(void));
static_assert(is_unbounded_array_type(^^Fn) == __is_unbounded_array(Fn));
static_assert(is_unbounded_array_type(^^int[]) == __is_unbounded_array(int[]));

static_assert(binary<int, int>());
static_assert(binary<int, Alias>());
static_assert(binary<int, long>());
static_assert(binary<Poly, Derived>());
static_assert(binary<Derived, Poly>());
static_assert(binary<Empty, VDerived>());
static_assert(binary<int &, int>());
static_assert(binary<int, Conv>());
static_assert(binary<Conv, int>());
static_assert(binary<Ctor, int>());
static_assert(binary<Agg, Agg>());
static_assert(binary<const int &, int>());
static_assert(binary<int &&, int &>());
static_assert(binary<Agg &, const Agg &>());
static_assert(binary<NonTrivial &, NonTrivial>());

// Variadic: more than one argument, and none.
static_assert(is_constructible_type(^^Ctor, {^^int, ^^long}));
static_assert(!is_constructible_type(^^Ctor, {^^int}));
static_assert(is_trivially_constructible_type(^^Agg, {}));
static_assert(!is_nothrow_constructible_type(^^NonTrivial, {}));
static_assert(is_constructible_type(^^Agg, {^^int, ^^double}) ==
              __is_constructible(Agg, int, double));

// Traits computed outside Sema.
static_assert(is_null_pointer_type(^^decltype(nullptr)));
static_assert(is_null_pointer_type(^^const decltype(nullptr)));
static_assert(!is_null_pointer_type(^^void *));
static_assert(is_reflection_type(^^info));
static_assert(is_reflection_type(^^const info));
static_assert(!is_reflection_type(^^int));
static_assert(is_structural_type(^^int));
static_assert(is_structural_type(^^Agg));
static_assert(is_structural_type(^^info));
static_assert(!is_structural_type(^^NonTrivial));
static_assert(!is_structural_type(^^int &&));

// C++26 [basic.fundamental]: std::meta::info is a fundamental type.
static_assert(is_fundamental_type(^^info) && is_scalar_type(^^info) &&
              !is_compound_type(^^info));

// The traits defined through others ([meta.unary.prop]).
static_assert(is_default_constructible_type(^^Agg));
static_assert(!is_default_constructible_type(^^Ctor));
static_assert(is_copy_constructible_type(^^Ctor));
static_assert(!is_trivially_copy_constructible_type(^^NonTrivial));
static_assert(is_move_constructible_type(^^NonTrivial));
static_assert(is_nothrow_move_constructible_type(^^Agg));
static_assert(is_copy_assignable_type(^^Agg));
static_assert(!is_copy_assignable_type(^^const int));
static_assert(is_trivially_move_assignable_type(^^int));
static_assert(!is_move_assignable_type(^^void));
static_assert(!is_copy_constructible_type(^^void));

