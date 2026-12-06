// RUN: %clang_cc1 -std=c++26 -freflection -fcxx-exceptions -fsyntax-only -verify=expected,thrower %s -fexperimental-new-constant-interpreter
// RUN: %clang_cc1 -std=c++26 -freflection -fcxx-exceptions -fsyntax-only -verify=expected,note -DNO_THROWER %s -fexperimental-new-constant-interpreter
// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify=expected,note %s -fexperimental-new-constant-interpreter

// Metafunction errors thrown as std::meta::exception (P3560, R10C), and the
// uncaught-exception note with what(). The thrower and the exception class
// stand in for <meta>'s.
//   thrower: C++26 exceptions and a thrower: the error is an exception;
//   note: no thrower (-DNO_THROWER) or no exceptions: the error is the note.

using info = decltype(^^int);
using size_t = decltype(sizeof 0);
namespace N {}

#if __has_feature(cxx_exceptions)
namespace std::meta {
struct exception {
  const char8_t *What;
  size_t Len;
  info From;
  constexpr const char8_t *what() const { return What; }
};
#ifndef NO_THROWER
consteval void __throw_meta_exception(const char8_t *what, size_t len,
                                      info from) {
  throw std::meta::exception{what, len, from}; // #throw
}
#endif
} // namespace std::meta
#endif

// Stands for a metafunction of <meta>: it calls the builtin.
consteval info checked(info r) {
  return __builtin_meta_test_info(r); // #builtin thrower-note {{in call to '__throw_meta_exception(}}
}

constexpr bool same(const char8_t *a, const char8_t *b) {
  while (*a && *a == *b)
    ++a, ++b;
  return *a == *b;
}

// No error: the value comes back.
static_assert(checked(^^int) == ^^int);

// Uncaught: the note gives the type and what(). (Called under 'if consteval':
// an immediate invocation of checked would be diagnosed on its own as well.)
constexpr info via(info r) {
  if consteval {
    return checked(r); // #via thrower-note {{in call to 'checked(}}
  }
  return r;
}
constexpr info r1 = via(^^N); // expected-error {{constexpr variable 'r1' must be initialized by a constant expression}} thrower-note {{in call to 'via(}}
// thrower-note@#throw {{uncaught exception of type 'std::meta::exception': 'expected a reflection of a type or a declaration, but got a namespace'}}
// note-note@#builtin {{expected a reflection of a type or a declaration, but got a namespace}}
// note-note-re@#via {{in call to 'checked({{.*}})'}}
// note-note-re@-4 {{in call to 'via({{.*}})'}}

#if __has_feature(cxx_exceptions) && !defined(NO_THROWER)
// Caught: what() is the text of the note, from() the metafunction.
consteval bool caught() {
  try {
    (void)checked(^^N);
  } catch (const std::meta::exception &e) {
    return same(e.What,
                u8"expected a reflection of a type or a declaration, but got "
                u8"a namespace") &&
           e.Len == 69 && e.From == ^^checked;
  }
  return false;
}
static_assert(caught());

consteval int caught_all() {
  try {
    (void)checked(^^N);
    return 1;
  } catch (...) {
    return 2;
  }
}
static_assert(caught_all() == 2);

// The builtin called directly in a function: from() is that function.
consteval bool direct() {
  try {
    (void)__builtin_meta_test_info(^^N);
  } catch (const std::meta::exception &e) {
    return e.From == ^^direct;
  }
  return false;
}
static_assert(direct());

// Destructors of the frames left by the exception run.
struct Counter {
  int *P;
  constexpr ~Counter() { ++*P; }
};
consteval info leave(int &n) {
  Counter c{&n};
  return checked(^^N);
}
consteval int unwound() {
  int n = 0;
  try {
    (void)leave(n);
  } catch (const std::meta::exception &) {
  }
  return n;
}
static_assert(unwound() == 1);
#endif

#if __has_feature(cxx_exceptions)
// what() of any uncaught class, virtual or not.
struct E {
  constexpr const char *what() const { return "plain what"; }
};
struct Base {
  constexpr virtual const char *what() const { return "base"; }
};
struct Derived : Base {
  constexpr const char *what() const override { return "derived"; }
};
struct NoWhat {
  int I;
};
constexpr int thrower(int k) {
  if (k == 1)
    throw E{}; // #throwE
  if (k == 2)
    throw Derived{}; // #throwDerived
  if (k == 3)
    throw NoWhat{7}; // #throwNoWhat
  return 0;
}
static_assert(thrower(0) == 0);
static_assert(thrower(1) == 0); // expected-error {{not an integral constant expression}} expected-note {{in call to 'thrower(}}
// expected-note@#throwE {{uncaught exception of type 'E': 'plain what'}}
static_assert(thrower(2) == 0); // expected-error {{not an integral constant expression}} expected-note {{in call to 'thrower(}}
// expected-note@#throwDerived {{uncaught exception of type 'Derived': 'derived'}}
static_assert(thrower(3) == 0); // expected-error {{not an integral constant expression}} expected-note {{in call to 'thrower(}}
// expected-note@#throwNoWhat {{uncaught exception of type 'NoWhat': '&NoWhat{7}'}}
#endif
