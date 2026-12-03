// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
// expected-no-diagnostics

// P3491 from the resource <meta> (R5), without a standard library (array
// arguments): is_string_literal, reflect_constant_string,
// reflect_constant_array, define_static_string, define_static_object.

#include <meta>

using std::meta::info;

consteval bool same(const char *a, const char *b) {
  while (*a && *a == *b)
    ++a, ++b;
  return *a == *b;
}

// is_string_literal.
constexpr char not_literal[] = "abc";
static_assert(std::is_string_literal("abc"));
static_assert(std::is_string_literal("abc" + 1));
static_assert(std::is_string_literal(u8"abc"));
static_assert(std::is_string_literal(U"abc"));
static_assert(!std::is_string_literal(not_literal));
static_assert(!std::is_string_literal(static_cast<const char *>(nullptr)));

// reflect_constant_string: a template parameter object of array type; the
// terminating null of a string literal is not repeated.
constexpr info hello = std::meta::reflect_constant_string("hello");
static_assert(std::meta::is_object(hello));
static_assert(!std::meta::is_variable(hello));
static_assert(std::meta::type_of(hello) == ^^const char[6]);
static_assert(std::meta::reflect_constant_string("hello") == hello);
static_assert(std::meta::type_of(std::meta::reflect_constant_string(not_literal)) ==
              ^^const char[5]);
static_assert(std::meta::type_of(std::meta::reflect_constant_string(u8"é")) ==
              ^^const char8_t[3]);

// define_static_string: the same object, by pointer.
constexpr const char *p = std::define_static_string("hello");
static_assert(same(p, "hello"));
static_assert(p == std::define_static_string("hello"));
static_assert(p == std::meta::extract<const char *>(hello));
static_assert(!std::is_string_literal(p));

// reflect_constant_array.
constexpr int ints[] = {1, 2, 3};
constexpr info arr = std::meta::reflect_constant_array(ints);
static_assert(std::meta::type_of(arr) == ^^const int[3]);
constexpr const int *q = std::meta::extract<const int *>(arr);
static_assert(q[0] == 1 && q[2] == 3);
static_assert(std::meta::reflect_constant_array(ints) == arr);

struct P { int x, y; };
constexpr P ps[] = {{1, 2}, {3, 4}};
constexpr const P *pp =
    std::meta::extract<const P *>(std::meta::reflect_constant_array(ps));
static_assert(pp[1].x == 3 && pp[1].y == 4);

// define_static_object.
constexpr const P *obj = std::define_static_object(P{5, 6});
static_assert(obj->x == 5 && obj->y == 6);
static_assert(obj == std::define_static_object(P{5, 6}));

// constant_of of an array: reflect_constant_array of its elements, the same
// template parameter object (P2996R13 [meta.reflection.extract]).
static_assert(std::meta::constant_of(^^ints) == arr);
static_assert(std::meta::constant_of(std::meta::object_of(^^ints)) == arr);
static_assert(std::meta::constant_of(arr) == arr);
static_assert(std::meta::type_of(std::meta::constant_of(^^ps)) ==
              ^^const P[2]);
static_assert(std::meta::constant_of(^^ps) ==
              std::meta::reflect_constant_array(ps));
constexpr int filled[4] = {7}; // elements 1..3 come from the array filler
static_assert(std::meta::constant_of(^^filled) ==
              std::meta::reflect_constant_array(filled));
static_assert(std::meta::extract<const int *>(
                  std::meta::constant_of(^^filled))[3] == 0);
