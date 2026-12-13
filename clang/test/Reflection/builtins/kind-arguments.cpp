// RUN: %clang_cc1 -std=c++26 -freflection -fcxx-exceptions -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
// expected-no-diagnostics

// The kind and count arguments of the builtins behind the type traits, the type
// transformations and the member queries of <meta>: a direct call with a value
// <meta> never passes fails the evaluation (here, throws) instead of crashing.

#include <meta>

using namespace std::meta;

consteval bool same(const char *a, const char *b) {
  while (*a && *a == *b)
    ++a, ++b;
  return *a == *b;
}

#define WHAT(call, text)                                                       \
  static_assert([] consteval {                                                 \
    info a[3] = {^^int, ^^int, ^^int};                                         \
    (void)a;                                                                   \
    try {                                                                      \
      (void)call;                                                              \
    } catch (const exception &e) {                                             \
      return same(e.what(), text);                                             \
    }                                                                          \
    return false;                                                              \
  }())

WHAT(__builtin_meta_type_trait(100000u, a, 1),
     "argument 1 of '__builtin_meta_type_trait' is not a kind of type trait");
WHAT(__builtin_meta_type_trait(0u, a, 3),
     "argument 3 of '__builtin_meta_type_trait' is 3, but the trait takes 1 type");
WHAT(__builtin_meta_type_transform(100000u, ^^int),
     "argument 1 of '__builtin_meta_type_transform' is not a kind of type transformation");
WHAT(__builtin_meta_members_gather(nullptr, 0, ^^::, 99u, info{}, info{}),
     "argument 4 of '__builtin_meta_members_gather' is not a kind of member query");

static_assert(is_same_type(^^int, ^^int) && remove_const(^^const int) == ^^int);
