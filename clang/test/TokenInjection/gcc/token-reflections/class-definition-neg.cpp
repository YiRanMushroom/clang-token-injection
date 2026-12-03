// Converted from gcc/testsuite/g++.dg/token-reflections/class-definition-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// project extension X1 — class_definition_of throws for classes without a written definition and for non-classes; member_specification_tokens_of throws for anything but a class definition

#include <meta>

struct Declared;
struct Defined { int v; void f() {} };
struct DefinedLater;
enum En { e1 };
enum class Scoped { s1 };
namespace N { int var; }
template <class T> struct OnlyDeclared;
template <class T> struct Tmpl { T t; };
template <> struct Tmpl<char>;            // explicit specialization, declared only
template <class T> using AliasTmpl = Tmpl<T>;
constexpr auto lam = [] { return 1; };

consteval bool throws(std::meta::info r) {
  try { (void)class_definition_of(r); return false; }
  catch (const std::meta::exception&) { return true; }
}

static_assert(!throws(^^Defined));
static_assert(throws(^^Declared));
static_assert(throws(^^OnlyDeclared));
static_assert(throws(^^OnlyDeclared<int>));
static_assert(throws(^^Tmpl<char>));
static_assert(!throws(^^Tmpl<int>));
static_assert(throws(^^AliasTmpl));               // an alias template is not a class template
static_assert(throws(^^En));                      // enums: out of scope
static_assert(throws(^^Scoped));
static_assert(throws(^^int));
static_assert(throws(^^N));
static_assert(throws(^^N::var));
static_assert(throws(^^Defined::v));
static_assert(throws(^^Defined::f));
static_assert(throws(std::meta::info{}));
static_assert(throws(^^decltype(lam)));           // closure types
static_assert(throws(class_definition_of(^^Defined)));   // the definition of a definition
static_assert(throws(function_body_of(^^Defined::f)));

// Availability follows the point of the query.
static_assert(throws(^^DefinedLater));
struct DefinedLater { int x; };
static_assert(!throws(^^DefinedLater));

// Inside its own definition a class has no definition yet.
struct Self {
  static constexpr bool inside = throws(^^Self);
};
static_assert(Self::inside);
static_assert(!throws(^^Self));

// A class made by define_aggregate was not written.
struct Agg;
consteval {
  define_aggregate(^^Agg, { data_member_spec(^^int, { .name = "m" }) });
}
static_assert(is_complete_type(^^Agg));
static_assert(throws(^^Agg));

// member_specification_tokens_of takes a class-definition reflection only.
consteval bool tokens_throw(std::meta::info r) {
  try { (void)member_specification_tokens_of(r); return false; }
  catch (const std::meta::exception&) { return true; }
}
static_assert(!tokens_throw(class_definition_of(^^Defined)));
static_assert(tokens_throw(^^Defined));
static_assert(tokens_throw(^^int));
static_assert(tokens_throw(std::meta::info{}));
static_assert(tokens_throw(function_body_of(^^Defined::f)));

// The function-body functions do not take a class definition.
consteval bool body_tokens_throw(std::meta::info r) {
  try { (void)body_tokens_of(r); return false; }
  catch (const std::meta::exception&) { return true; }
}
static_assert(body_tokens_throw(class_definition_of(^^Defined)));

// clang: an escaping exception is the error of the constant expression (the
// initializer of the constexpr variable); the uncaught exception is a note.
constexpr auto t = class_definition_of(^^Declared);              // expected-error {{must be initialized by a constant expression}} expected-note@*:* {{uncaught exception}}
constexpr auto v = member_specification_tokens_of(^^Defined);    // expected-error {{must be initialized by a constant expression}} expected-note@*:* {{uncaught exception}}

// A class definition cannot be spliced.
int w = [: class_definition_of(^^Defined) :];                    // expected-error {{cannot splice}}
