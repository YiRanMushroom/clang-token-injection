// RUN: %clang_cc1 -std=c++26 -freflection -fcxx-exceptions -fsyntax-only -verify=expected,exc %s -fexperimental-new-constant-interpreter
// RUN: %clang_cc1 -std=c++26 -freflection -fcxx-exceptions -fsyntax-only -verify=expected,exc -DSTD -I %S/Inputs/exception-stdlib %s -fexperimental-new-constant-interpreter
// RUN: %clang_cc1 -std=c++26 -freflection -fcxx-exceptions -fsyntax-only -verify=expected,exc -DSTD -DBASE -DCONSTEXPR_STD_EXCEPTION -I %S/Inputs/exception-stdlib %s -fexperimental-new-constant-interpreter
// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify=expected,noexc %s -fexperimental-new-constant-interpreter

// std::meta::exception (P3560) from the resource <meta> (R10D), with no
// standard library, with a C++20 one (STD; Inputs/exception-stdlib), and with
// one whose std::exception is constexpr (BASE, P3378); and metafunction errors
// thrown through std::meta::__throw_meta_exception (R10C).
// FIXME: (^^x) is parenthesized before &&: R1-PARSE-AMP.

#include <meta>

namespace N {}

consteval bool same(const char *a, const char *b) {
  while (*a && *a == *b)
    ++a, ++b;
  return *a == *b;
}
consteval bool same(const char8_t *a, const char8_t *b) {
  while (*a && *a == *b)
    ++a, ++b;
  return *a == *b;
}
#ifdef STD
consteval const char8_t *text(std::u8string_view v) { return v.data(); }
#else
consteval const char8_t *text(const char8_t *p) { return p; }
#endif

// Stands for a metafunction of <meta>: it calls the builtin.
consteval std::meta::info checked(std::meta::info r) {
  return __builtin_meta_test_info(r); // #builtin exc-note {{in call to '__throw_meta_exception(}}
}

// The class, with or without exceptions: what(), u8what(), from(), copies.
consteval bool members() {
  std::meta::exception e(u8"bad thing", ^^int);
  if (!same(e.what(), "bad thing") || !same(text(e.u8what()), u8"bad thing") ||
      e.from() != ^^int)
    return false;
  std::meta::exception n("narrow", ^^N);
  if (!same(n.what(), "narrow") || !same(text(n.u8what()), u8"narrow") ||
      n.from() != ^^N)
    return false;
  std::meta::exception c = e;
  std::meta::exception m = static_cast<std::meta::exception &&>(c);
  if (!same(m.what(), "bad thing") || !same(c.what(), "") || m.from() != ^^int)
    return false;
  c = n;
  m = static_cast<std::meta::exception &&>(n);
  return same(c.what(), "narrow") && same(m.what(), "narrow") &&
         c.from() == (^^N) && same(n.what(), "");
}
static_assert(members());

consteval bool utf8() {
  std::meta::exception e(u8"été", ^^int);
  return same(e.what(), "\xc3\xa9t\xc3\xa9");
}
static_assert(utf8());

#ifdef STD
// where() is the place of the construction.
consteval bool where() {
  std::meta::exception e(u8"x", ^^int);
  return e.where().line() == __LINE__ - 1;
}
static_assert(where());
#endif

// No error: the value comes back.
static_assert(checked(^^int) == ^^int);

// Uncaught metafunction error: with exceptions the note gives what(). (Called
// under 'if consteval': an immediate invocation of checked would be diagnosed
// on its own as well.)
constexpr std::meta::info via(std::meta::info r) {
  if consteval {
    return checked(r); // #via exc-note {{in call to 'checked(}}
  }
  return r;
}
constexpr std::meta::info r1 = via(^^N); // expected-error {{constexpr variable 'r1' must be initialized by a constant expression}} exc-note {{in call to 'via(}}
// exc-note@__meta/exception.h:* {{uncaught exception of type 'std::meta::exception': 'expected a reflection of a type or a declaration, but got a namespace'}}
// noexc-note@#builtin {{expected a reflection of a type or a declaration, but got a namespace}}
// noexc-note-re@#via {{in call to 'checked({{.*}})'}}
// noexc-note-re@-4 {{in call to 'via({{.*}})'}}

#if __has_feature(cxx_exceptions)
// Thrown and caught in user code.
consteval bool user() {
  try {
    throw std::meta::exception(u8"user", ^^N);
  } catch (const std::meta::exception &e) {
    return same(e.what(), "user") && e.from() == (^^N);
  }
  return false;
}
static_assert(user());

consteval bool by_value() {
  try {
    throw std::meta::exception("value", ^^int);
  } catch (std::meta::exception e) {
    return same(text(e.u8what()), u8"value") && e.from() == (^^int);
  }
  return false;
}
static_assert(by_value());

// (Under 'if consteval': an immediate invocation of the constructor could not
// hold the storage of the text.)
constexpr int throw_user() {
  if consteval {
    throw std::meta::exception(u8"oops", ^^N); // #throwUser
  }
  return 0;
}
constexpr int uncaught_user = throw_user(); // expected-error {{constexpr variable 'uncaught_user' must be initialized by a constant expression}} exc-note {{in call to 'throw_user(}}
// exc-note@#throwUser {{uncaught exception of type 'std::meta::exception': 'oops'}}

// A metafunction error caught: what() is the text of the note, from() the
// metafunction.
consteval bool caught() {
  try {
    (void)checked(^^N);
  } catch (const std::meta::exception &e) {
    return same(e.what(), "expected a reflection of a type or a declaration, "
                          "but got a namespace") &&
           e.from() == ^^checked;
  }
  return false;
}
static_assert(caught());

#ifdef STD
// symbol_of of a value that is not an enumerator (library-side check).
consteval bool caught_symbol() {
  try {
    (void)std::meta::symbol_of(std::meta::operators(0));
  } catch (const std::meta::exception &e) {
    return same(e.what(), "the value is not an enumerator of "
                          "std::meta::operators") &&
           e.from() == ^^std::meta::symbol_of;
  }
  return false;
}
static_assert(caught_symbol());

// from() is the metafunction the program called, not the helper of <meta>
// that reached the builtin, and where() is the location of that call (as GCC).
consteval bool caught_from_where() {
  try {
    (void)std::meta::is_class_type(^^N);
  } catch (const std::meta::exception &e) {
    return e.from() == ^^std::meta::is_class_type &&
           e.where().line() == __LINE__ - 3;
  }
  return false;
}
static_assert(caught_from_where());

// The same for an error <meta> detects itself (__builtin_meta_library_error).
consteval bool library_from_where() {
  try {
    (void)std::meta::symbol_of(std::meta::operators(0));
  } catch (const std::meta::exception &e) {
    return e.from() == ^^std::meta::symbol_of &&
           e.where().line() == __LINE__ - 3;
  }
  return false;
}
static_assert(library_from_where());
#endif

#ifdef BASE
// With a constexpr std::exception (P3378) it is the base.
static_assert(__is_base_of(std::exception, std::meta::exception));
consteval bool as_std() {
  try {
    (void)checked(^^N);
  } catch (const std::exception &e) {
    return same(e.what(), "expected a reflection of a type or a declaration, "
                          "but got a namespace");
  }
  return false;
}
static_assert(as_std());
#endif
#endif
