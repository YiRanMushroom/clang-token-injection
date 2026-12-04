// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter

// ^^C::C, a nested-name-specifier nominating C followed by the
// injected-class-name of C, names the constructors of C ([class.qual]/2), as
// in the GCC fork: in the class, before the implicit constructors are
// declared, a single constructor is reflected; where there are several, it is
// an overload set. Unqualified, ^^C is the class (FIX-REFL-CTOR-NAME).

#include <meta>

struct S {
  S() = default;
  static constexpr auto in = ^^S::S;
  static constexpr auto cls = ^^S;
};
static_assert(std::meta::is_constructor(S::in));
static_assert(!std::meta::is_type(S::in));
static_assert(std::meta::is_type(S::cls));

struct T {
  T();
  T(int);
  static constexpr auto in = ^^T::T; // expected-error {{cannot take the reflection of an overload set}}
};
constexpr auto out = ^^S::S; // expected-error {{cannot take the reflection of an overload set}}
