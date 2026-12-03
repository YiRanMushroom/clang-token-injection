// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify -DSTD -I %S/../Inputs/exception-stdlib %s -fexperimental-new-constant-interpreter

// G1, [meta.reflection.names] and [meta.reflection.operators]: identifier_of,
// u8identifier_of, has_identifier, display_string_of, u8display_string_of,
// operator_of, symbol_of, source_location_of; the builtins, and <meta> with
// no standard library and with a minimal one (STD: string_view,
// source_location).

#include <meta>

using info = decltype(^^int);

consteval bool eq(const char *a, const char *b) {
  while (*a && *a == *b)
    ++a, ++b;
  return *a == *b;
}
consteval bool eq(const char8_t *a, const char8_t *b) {
  while (*a && *a == *b)
    ++a, ++b;
  return *a == *b;
}
consteval bool id_is(info r, const char *name) {
  return eq(__builtin_meta_identifier_of(r), name);
}
consteval bool display_is(info r, const char *s) {
  return eq(__builtin_meta_display_string_of(r), s);
}

namespace N {
struct S {
  int m;
  void f();
  operator int();
  bool operator==(const S &) const;
  template <class T> void tf(T);
  template <class T> bool operator<(T) const;
  template <class T> operator T *();
};
enum E { e1 };
enum class EC { x };
} // namespace N
namespace NA = N;

int var;
void fn(int a, int b);
typedef struct { int z; } Anon;
typedef enum { q } QE;
using Alias = int;
template <class T> struct TS {};
template <class T> using TA = TS<T>;
template <class T> int vt = 0;
template <class T> void ft(T) {}
int operator""_ud(unsigned long long);
template <char...> int operator""_t();
struct D : N::S {};

// identifier_of.
static_assert(id_is(^^N, "N"));
static_assert(id_is(^^NA, "NA"));
static_assert(id_is(^^N::S, "S"));
static_assert(id_is(^^N::S::m, "m"));
static_assert(id_is(^^N::S::f, "f"));
static_assert(id_is(^^N::S::tf, "tf"));
static_assert(id_is(^^N::E, "E"));
static_assert(id_is(^^N::e1, "e1"));
static_assert(id_is(^^N::EC, "EC"));
static_assert(id_is(^^var, "var"));
static_assert(id_is(^^fn, "fn"));
static_assert(id_is(^^Anon, "Anon"));
static_assert(id_is(^^QE, "QE"));
static_assert(id_is(^^Alias, "Alias"));
static_assert(id_is(^^TS, "TS"));
static_assert(id_is(^^TA, "TA"));
static_assert(id_is(^^vt, "vt"));
static_assert(id_is(^^ft, "ft"));
static_assert(id_is(^^operator""_ud, "_ud"));
static_assert(id_is(^^operator""_t, "_t"));
static_assert(eq(__builtin_meta_u8identifier_of(^^N::S), u8"S"));

// has_identifier agrees with identifier_of.
static_assert(__builtin_meta_has_identifier(^^N::S));
static_assert(__builtin_meta_has_identifier(^^Anon));
static_assert(__builtin_meta_has_identifier(^^operator""_ud));
static_assert(__builtin_meta_has_identifier(^^NA));
static_assert(!__builtin_meta_has_identifier(^^int));
static_assert(!__builtin_meta_has_identifier(^^const N::S));
static_assert(!__builtin_meta_has_identifier(^^TS<int>));
static_assert(!__builtin_meta_has_identifier(^^TA<int>));
static_assert(!__builtin_meta_has_identifier(^^ft<int>));
static_assert(!__builtin_meta_has_identifier(^^vt<int>));
static_assert(!__builtin_meta_has_identifier(^^N::S::operator==));
static_assert(!__builtin_meta_has_identifier(^^N::S::operator int));
static_assert(!__builtin_meta_has_identifier(^^N::S::operator<));
static_assert(!__builtin_meta_has_identifier(^^::));
static_assert(!__builtin_meta_has_identifier(info{}));
static_assert(std::meta::has_identifier(^^var));

// Reflections without an identifier: identifier_of is not a constant
// expression. The notes point at the failing builtin call (in id_is, line
// 25, or in <meta>), as for any failure in a constant evaluation.
static_assert(id_is(^^int, "")); // expected-error {{not an integral constant expression}} \
                                 // expected-note@25 {{reflected a type is anonymous and has no associated identifier}} \
                                 // expected-note {{in call to}}
static_assert(id_is(^^TS<int>, "")); // expected-error {{not an integral constant expression}} \
                                     // expected-note@25 {{names of template specializations are not identifiers}} \
                                     // expected-note {{in call to}}
static_assert(id_is(^^N::S::operator==, "")); // expected-error {{not an integral constant expression}} \
                                              // expected-note@25 {{names of operators are not identifiers}} \
                                              // expected-note {{in call to}}
static_assert(id_is(^^N::S::operator int, "")); // expected-error {{not an integral constant expression}} \
                                                // expected-note@25 {{names of conversion functions are not identifiers}} \
                                                // expected-note {{in call to}}
static_assert(id_is(^^N::S::operator<, "")); // expected-error {{not an integral constant expression}} \
                                             // expected-note@25 {{names of operator templates are not identifiers}} \
                                             // expected-note {{in call to}}
static_assert(id_is(^^::, "")); // expected-error {{not an integral constant expression}} \
                                // expected-note@25 {{the global namespace has no associated identifier}} \
                                // expected-note {{in call to}}
static_assert(id_is(info{}, "")); // expected-error {{not an integral constant expression}} \
                                  // expected-note@25 {{the null reflection has no associated identifier}} \
                                  // expected-note {{in call to}}

// operator_of.
static_assert(std::meta::operator_of(^^N::S::operator==) ==
              std::meta::op_equals_equals);
static_assert(std::meta::operator_of(^^N::S::operator<) == std::meta::op_less);
static_assert(static_cast<int>(std::meta::op_equals_equals) == 29);
static_assert(std::meta::operator_of(^^fn) == std::meta::op_new); // expected-error {{not an integral constant expression}} \
                                                                 // expected-note@__meta/names.h:* {{a function is not an operator or operator template}} \
                                                                 // expected-note {{in call to}}

// display_string_of.
static_assert(display_is(^^int, "int"));
static_assert(display_is(^^const int, "const int"));
static_assert(display_is(^^var, "var"));
static_assert(display_is(^^N::S::m, "m"));
static_assert(display_is(^^N, "N"));
static_assert(display_is(^^::, "(global-namespace)"));
static_assert(display_is(info{}, "(null-reflection)"));
static_assert(display_is(^^TS, "TS"));
static_assert(display_is(^^N::S::operator==, "operator=="));
static_assert(display_is(^^N::S::operator<, "operator template"));
static_assert(display_is(^^operator""_ud, "operator\"\"_ud"));
static_assert(eq(__builtin_meta_u8display_string_of(^^var), u8"var"));

#ifdef STD
consteval bool sv_is(std::string_view s, const char *t) {
  for (decltype(sizeof 0) i = 0; i != s.size(); ++i)
    if (s.data()[i] != t[i])
      return false;
  return t[s.size()] == 0;
}
static_assert(sv_is(std::meta::identifier_of(^^N::S::m), "m"));
static_assert(std::meta::u8identifier_of(^^var).size() == 3);
static_assert(sv_is(std::meta::display_string_of(^^int), "int"));
static_assert(std::meta::u8display_string_of(^^int).size() == 3);
static_assert(sv_is(std::meta::symbol_of(std::meta::op_caret_equals), "^="));
static_assert(sv_is(std::meta::symbol_of(std::meta::op_co_await), "co_await"));
static_assert(sv_is(std::meta::symbol_of(std::meta::op_comma), ","));
static_assert(std::meta::u8symbol_of(std::meta::op_spaceship).size() == 3);
// Not an enumerator: std::meta::exception with exceptions (exception.cpp),
// otherwise the evaluation stops at a named non-constexpr function.
static_assert(std::meta::symbol_of(std::meta::operators(0)).size() == 0); // expected-error {{not an integral constant expression}} \
                                                                          // expected-note@__meta/names.h:* {{non-constexpr function '__symbol_of_requires_an_enumerator_of_operators' cannot be used in a constant expression}} \
                                                                          // expected-note@__meta/names.h:* {{declared here}} \
                                                                          // expected-note@__meta/names.h:* {{in call to '__symbol_of<char>}} \
                                                                          // expected-note {{in call to 'symbol_of}}

// source_location_of: the location of the declaration; none (a
// default-constructed source_location) for a reflection without one.
int loc_var; constexpr unsigned loc_line = __LINE__;
static_assert(std::meta::source_location_of(^^loc_var).line() == loc_line);
static_assert(std::meta::source_location_of(^^N::S).line() == 32);
static_assert(std::meta::source_location_of(^^int).line() == 0);
static_assert(std::meta::source_location_of(info{}).line() == 0);
#else
// Without std::source_location, the builtin cannot form its result.
consteval void no_source_location() {
  (void)__builtin_meta_source_location_of(^^var); // expected-error {{'std::source_location::__impl' was not found}}
}
#endif
