// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Xclang -verify %s
// expected-no-diagnostics

// reflect_constant_string and reflect_constant_array return ^^P for a
// template parameter object P ([meta.define.static]); define_static_string
// and define_static_array point into that object, and constant_of of an array
// is reflect_constant_array of its elements. A template parameter object is an
// object, not a variable ([temp.param]): the queries of
// [meta.reflection.queries] classify it as an object of static storage
// duration that has no name, no parent and no linkage.

#include <array>
#include <meta>
#include <span>
#include <vector>

using namespace std::meta;

consteval bool throws_identifier_of(info r) {
  try {
    (void)identifier_of(r);
  } catch (exception &) {
    return true;
  }
  return false;
}
consteval bool throws_parent_of(info r) {
  try {
    (void)parent_of(r);
  } catch (exception &) {
    return true;
  }
  return false;
}

consteval bool is_static_object(info r) {
  return is_object(r) && !is_variable(r) && !is_value(r) && !is_type(r) &&
         !is_function(r) && !is_enumerator(r) && !is_structured_binding(r) &&
         !is_nonstatic_data_member(r) && !is_static_member(r) &&
         !is_function_parameter(r) && !is_template(r) && !is_namespace(r) &&
         !is_base(r) && !is_data_member_spec(r) && !is_annotation(r) &&
         // No name, so no parent and no linkage ([basic.pre]: an object is
         // not an entity; [meta.reflection.queries] has_parent, has_linkage).
         !has_identifier(r) && throws_identifier_of(r) && !has_parent(r) &&
         throws_parent_of(r) && !has_linkage(r) && !has_internal_linkage(r) &&
         !has_module_linkage(r) && !has_external_linkage(r) &&
         !has_c_language_linkage(r) && !has_template_arguments(r) &&
         !is_class_member(r) && !is_namespace_member(r) && !is_public(r) &&
         !is_protected(r) && !is_private(r) &&
         // A template parameter object has static storage duration.
         has_static_storage_duration(r) && !has_thread_storage_duration(r) &&
         !has_automatic_storage_duration(r) &&
         // Its type is const T; const T[N] for the arrays, which is a const
         // type ([basic.type.qualifier]).
         is_const(r) && !is_volatile(r) &&
         is_accessible(r, access_context::unchecked()) &&
         // object_of gives it back, and so does constant_of (its value is
         // that of the template parameter object itself).
         object_of(r) == r && constant_of(r) == r;
}

constexpr int ints[] = {1, 2, 3};
constexpr info rs = reflect_constant_string("hi");
constexpr info ra = reflect_constant_array(ints);

// reflect_constant_string.
static_assert(is_static_object(rs));
static_assert(type_of(rs) == ^^const char[3]);
static_assert(size_of(rs) == 3);
static_assert(sizeof([:rs:]) == 3 && [:rs:][1] == 'i' && [:rs:][2] == 0);

// reflect_constant_array.
static_assert(is_static_object(ra));
static_assert(type_of(ra) == ^^const int[3]);
static_assert(size_of(ra) == 3 * sizeof(int));
static_assert([:ra:][1] == 2);

// constant_of of an array variable: the same object.
static_assert(constant_of(^^ints) == ra);
static_assert(is_static_object(constant_of(^^ints)));

// define_static_string: a pointer to the first element of the object; an
// element is an object (a subobject), not a variable either.
constexpr const char *ds = std::define_static_string("hi");
static_assert(ds == extract<const char *>(rs));
static_assert(&[:rs:][0] == ds);
static_assert(is_object(reflect_object(ds[1])));
static_assert(!is_variable(reflect_object(ds[1])));
static_assert(!has_identifier(reflect_object(ds[1])));
static_assert(!has_parent(reflect_object(ds[1])));
static_assert(type_of(reflect_object(ds[1])) == ^^const char);
static_assert(has_static_storage_duration(reflect_object(ds[1])));

// define_static_array: a span over the same object.
constexpr auto da = std::define_static_array(ints);
static_assert(&da[0] == extract<const int *>(ra));
static_assert(reflect_constant_array(da) == ra);
static_assert(is_object(reflect_object(da[2])));
static_assert(!is_variable(reflect_object(da[2])));
static_assert(!has_parent(reflect_object(da[2])));
static_assert(type_of(reflect_object(da[2])) == ^^const int);

// The template parameter object of a class type: reflect_constant, the
// object a constant template parameter names, a template argument, the value
// of an annotation.
struct P {
  int x;
};
template <P p> consteval info object_of_param() { return reflect_object(p); }
template <P p> struct X {};
struct [[= P{4}]] A {};
constexpr info rp = reflect_constant(P{1});
static_assert(is_static_object(rp));
static_assert(type_of(rp) == ^^const P);
static_assert(object_of_param<P{1}>() == rp);
static_assert(template_arguments_of(^^X<P{1}>)[0] == rp);
static_assert(is_static_object(constant_of(annotations_of(^^A)[0])));
static_assert(constant_of(annotations_of(^^A)[0]) == reflect_constant(P{4}));

// An empty range: the template parameter object of type const array<T, 0>.
constexpr info re = reflect_constant_array(std::vector<int>{});
static_assert(is_static_object(re));
static_assert(type_of(re) == ^^const std::array<int, 0>);
static_assert(re == reflect_constant(std::array<int, 0>{}));
static_assert(std::define_static_array(std::vector<int>{}).empty());

// A range that is not an array.
static_assert(reflect_constant_array(std::vector{1, 2, 3}) == ra);
static_assert(reflect_constant_string(std::vector{'h', 'i'}) == rs);

// A reference template parameter bound to the array object.
template <const char (&s)[3]> struct Y {};
using YS = Y<([:rs:])>;
static_assert(template_arguments_of(dealias(^^YS))[0] == rs);
