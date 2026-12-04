// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
// expected-no-diagnostics

// display_string_of of a value reflection prints an enumeration value as its
// qualified enumerator, else as a cast, also inside a class value (the GCC
// fork: lib::e1, lib::F::f2, (lib::F)7, S{lib::e1, 3}).

consteval bool eq(const char *a, const char *b) {
  while (*a && *a == *b)
    ++a, ++b;
  return *a == *b;
}
consteval bool display_is(decltype(^^int) r, const char *s) {
  return eq(__builtin_meta_display_string_of(r), s);
}

namespace lib {
enum E { e0, e1 };
enum class F { f2 = 2 };
enum G : unsigned char {};
} // namespace lib
struct S { lib::E e; int i; };

static_assert(display_is(__builtin_meta_reflect_constant(lib::e1), "lib::e1"));
static_assert(display_is(__builtin_meta_reflect_constant(lib::F::f2), "lib::F::f2"));
static_assert(display_is(__builtin_meta_reflect_constant((lib::F)7), "(lib::F)7"));
static_assert(display_is(__builtin_meta_reflect_constant(lib::G(4)), "(lib::G)4"));
static_assert(display_is(__builtin_meta_reflect_constant(42), "42"));
static_assert(display_is(__builtin_meta_reflect_constant(42u), "42"));
static_assert(display_is(__builtin_meta_reflect_constant(true), "true"));
static_assert(display_is(__builtin_meta_reflect_constant(S{lib::e1, 3}), "S{lib::e1, 3}"));
