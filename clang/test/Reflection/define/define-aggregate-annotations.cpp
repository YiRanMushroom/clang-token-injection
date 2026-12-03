// RUN: %clang_cc1 -std=c++26 -freflection -fcxx-exceptions -fsyntax-only -verify %s -fexperimental-new-constant-interpreter

// data_member_options::annotations (P3795R2, R5): the description holds
// constant_of of each annotation, define_aggregate gives the member those
// annotations. From the resource <meta> without a standard library; the
// annotations of a member are read with the native gather (query 8) that
// annotations_of uses.

#include <meta>

using std::meta::info;
using std::meta::data_member_spec;
using std::meta::define_aggregate;
using std::meta::reflect_constant;
using size_t = __SIZE_TYPE__;

consteval size_t count(info r, info ty = info{}) {
  return __builtin_meta_members_gather(nullptr, 0, r, 8, ty, info{});
}
consteval info nth(info r, size_t i) {
  size_t n = count(r);
  info *p = new info[n];
  (void)__builtin_meta_members_gather(p, n, r, 8, info{}, info{});
  info x = p[i];
  delete[] p;
  return x;
}

struct Tag {
  int v;
};
constexpr int answer = 42;
constexpr int arr[] = {1, 2};
int mut = 0; // #mut
void fn();

// The annotations are part of the description.
static_assert(data_member_spec(^^int, {.name = "a", .annotations = {reflect_constant(1)}}) ==
              data_member_spec(^^int, {.name = "a", .annotations = {reflect_constant(1)}}));
static_assert(data_member_spec(^^int, {.name = "a", .annotations = {reflect_constant(1)}}) !=
              data_member_spec(^^int, {.name = "a", .annotations = {reflect_constant(2)}}));
static_assert(data_member_spec(^^int, {.name = "a", .annotations = {reflect_constant(1)}}) !=
              data_member_spec(^^int, {.name = "a"}));
static_assert(data_member_spec(^^int, {.name = "a", .annotations = {reflect_constant(1), reflect_constant(2)}}) !=
              data_member_spec(^^int, {.name = "a", .annotations = {reflect_constant(2), reflect_constant(1)}}));
// ... as constant_of of each element.
static_assert(data_member_spec(^^int, {.name = "a", .annotations = {^^answer}}) ==
              data_member_spec(^^int, {.name = "a", .annotations = {reflect_constant(42)}}));

consteval bool valid(info type, std::meta::data_member_options options) {
  try {
    (void)data_member_spec(type, options);
    return true;
  } catch (const std::meta::exception &) {
    return false;
  }
}
static_assert(valid(^^int, {.name = "b", .bit_width = 3, .annotations = {reflect_constant(1)}}));
static_assert(valid(^^int, {.name = "a", .annotations = {reflect_constant(Tag{1})}}));
// An unnamed bit-field has no annotations.
static_assert(!valid(^^int, {.bit_width = 3, .annotations = {reflect_constant(1)}}));
// Each annotation has a non-array object type ...
static_assert(!valid(^^int, {.name = "a", .annotations = {^^int}}));
static_assert(!valid(^^int, {.name = "a", .annotations = {^^arr}}));
static_assert(!valid(^^int, {.name = "a", .annotations = {^^fn}}));
static_assert(!valid(^^int, {.name = "a", .annotations = {info{}}}));
// ... and a constant value: constant_of of a variable that is not usable in
// constant expressions is not a constant expression (no exception; as GCC).
static_assert(!valid(^^int, {.name = "a", .annotations = {^^mut}}));
// expected-error@-1 {{static assertion expression is not an integral constant expression}}
// expected-note@*:* {{read of non-const variable}}
// expected-note@#mut {{declared here}}

// define_aggregate gives the members the annotations, in order.
struct S;
consteval {
  info ms[] = {data_member_spec(^^int, {.name = "x", .annotations = {reflect_constant(1), reflect_constant(Tag{7})}}),
               data_member_spec(^^char, {.name = "y"})};
  define_aggregate(^^S, ms);
}
static_assert(count(^^S::x) == 2);
static_assert(count(^^S::y) == 0);
static_assert(count(^^S::x, ^^Tag) == 1);
static_assert(std::meta::is_annotation(nth(^^S::x, 0)));
static_assert(std::meta::extract<int>(nth(^^S::x, 0)) == 1);
// The annotation is a template parameter object: its type is const (as GCC).
static_assert(std::meta::type_of(nth(^^S::x, 1)) == ^^const Tag);
static_assert(std::meta::extract<Tag>(nth(^^S::x, 1)).v == 7);
static_assert(std::meta::constant_of(nth(^^S::x, 1)) == reflect_constant(Tag{7}));
