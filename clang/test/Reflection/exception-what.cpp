// RUN: %clang_cc1 -std=c++26 -freflection -fcxx-exceptions -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
// expected-no-diagnostics

// what() of the std::meta::exception a metafunction throws is the GCC fork's
// text (observable program behaviour; g++.dg/reflect/eh5.C), from one table
// (meta::getMetaExceptionText). The metafunctions here need no standard
// library; R-I1-GCC eh5.C/eh6.C cover more with libstdc++.

#include <meta>

using namespace std::meta;

consteval bool same(const char *a, const char *b) {
  while (*a && *a == *b)
    ++a, ++b;
  return *a == *b;
}

#define WHAT(call, text)                                                       \
  static_assert([] consteval {                                                 \
    try {                                                                      \
      (void)call;                                                              \
    } catch (const exception &e) {                                             \
      return same(e.what(), text);                                             \
    }                                                                          \
    return false;                                                              \
  }())


WHAT(is_class_type(^^::), "reflection does not represent a type");
WHAT(remove_const(^^::), "reflection does not represent a type");
WHAT(return_type_of(^^int), "reflection does not represent a function or "
                            "function type with a return type");
WHAT(type_of(^^::), "reflection does not have a type");
WHAT(parent_of(^^::), "reflection does not represent an entity with parent");
WHAT(size_of(^^::), "reflection not suitable for size_of");
WHAT(offset_of(^^::), "reflection unsuitable for offset_of");
// A member of a class still being defined.
struct Open {
  int a;
  WHAT(offset_of(^^a), "the class is not complete yet");
};
WHAT(extract<int>(^^::), "reflection does not represent an annotation or a "
                         "valid argument to a splice-expression");
constexpr const char *lit = "ab";
// constant_of(r) is reflect_constant([: r :]).
WHAT(constant_of(^^lit), "provided value cannot be represented by a reflection");
WHAT(data_member_spec(^^int, {.name = "consteval"}), "name is a keyword");
WHAT(data_member_spec(^^int, {.name = "x", .bit_width = -1}),
     "bit_width is negative");
