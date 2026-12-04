// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -fexperimental-new-constant-interpreter -verify=warn %s
// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -fexperimental-new-constant-interpreter -pedantic-errors -verify=err %s
// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -fexperimental-new-constant-interpreter -Wno-missing-template-keyword -verify=none %s
//
// A splice of a template in an expression without 'template' (GCC
// g++.dg/reflect/diag1a.C, diag1b.C): with template arguments, or designating
// a function template, it is accepted as the splice with 'template' it would
// be valid as, after a warning in -Wmissing-template-keyword (an error with
// -pedantic-errors). A '<' after a non-dependent splice of a function,
// variable or concept template starts its template argument list; after a
// dependent splice, or a splice of anything else, it is a comparison.
// none-no-diagnostics

using info = decltype(^^int);

struct S {
  template <typename T> int tfn(T) { return 1; }
  template <typename T> static constexpr int sv = 3;
};
template <typename T> constexpr T fortytwo = 42;
template <typename T> constexpr int fn(T) { return 2; }

void f() {
  S s;
  s.[: ^^S::tfn :](42); // warn-warning {{requires the 'template' keyword}} err-error {{requires the 'template' keyword}}
  s.template [: ^^S::tfn :](42);
  s.[: ^^S::tfn :]<int>(42); // warn-warning {{requires the 'template' keyword}} err-error {{requires the 'template' keyword}}
  (void)s.[: ^^S::sv :]<int>; // warn-warning {{requires the 'template' keyword}} err-error {{requires the 'template' keyword}}

  constexpr auto r = ^^fortytwo;
  constexpr int i1 = [:r:]<int>; // warn-warning {{requires the 'template' keyword}} err-error {{requires the 'template' keyword}}
  constexpr int i2 = template [:r:]<int>;
  static_assert(i1 == 42 && i2 == 42);
  static_assert([: ^^fn :](0) == 2); // warn-warning {{requires the 'template' keyword}} err-error {{requires the 'template' keyword}}
  static_assert([: ^^fn :]<long>(0) == 2); // warn-warning {{requires the 'template' keyword}} err-error {{requires the 'template' keyword}}
}

// Comparisons.
constexpr int x = 3;
template <info R> constexpr bool lt() { return [:R:] < 5; }
static_assert(lt<^^x>());
template <info R> constexpr bool lt2() { return [:R:] < 5 && 2 > 1; }
static_assert(lt2<^^x>());
constexpr bool h = [:^^x:] < 5;
static_assert(h);

// At instantiation: a dependent splice of a function template.
template <info R> constexpr int call() { return [:R:](0); } // warn-warning {{requires the 'template' keyword}} err-error {{requires the 'template' keyword}}
static_assert(call<^^fn>() == 2); // warn-note {{in instantiation of}} err-note {{in instantiation of}}
