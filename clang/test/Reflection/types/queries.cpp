// G5 type queries (is_complete_type, is_enumerable_type), rank, extent,
// type_order, and the traits that cannot be applied.

// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify -I %S/Inputs %s -fexperimental-new-constant-interpreter

#include <meta>

using namespace std::meta;

struct Complete {};
struct Incomplete;
template <class T> struct Tmpl { T t; };
using TmplAlias = Tmpl<char>;
enum Opaque : int;
enum Defined { d0 };
using DefinedAlias = Defined;
int var;

// [meta.reflection.queries]
static_assert(is_complete_type(^^int));
static_assert(is_complete_type(^^Complete));
static_assert(is_complete_type(^^const Complete));
static_assert(!is_complete_type(^^Incomplete));
static_assert(!is_complete_type(^^void));
static_assert(!is_complete_type(^^int[]));
static_assert(is_complete_type(^^Opaque));
// A specialization is instantiated, also when named through an alias.
static_assert(is_complete_type(^^TmplAlias));
static_assert(is_complete_type(^^Tmpl<int>));
// Not a type.
static_assert(!is_complete_type(^^var));
static_assert(!is_complete_type(^^Tmpl));

static_assert(is_enumerable_type(^^Complete));
static_assert(is_enumerable_type(^^Defined));
static_assert(is_enumerable_type(^^DefinedAlias));
static_assert(is_enumerable_type(^^Tmpl<long>));
static_assert(!is_enumerable_type(^^Incomplete));
static_assert(!is_enumerable_type(^^Opaque));
static_assert(!is_enumerable_type(^^int));
static_assert(!is_enumerable_type(^^Complete *));
static_assert(!is_enumerable_type(^^var));

struct BeingDefined {
  static_assert(!is_complete_type(^^BeingDefined));
  static_assert(!is_enumerable_type(^^BeingDefined));
};
static_assert(is_enumerable_type(^^BeingDefined));

enum InsideEnum {
  i0 = is_enumerable_type(^^InsideEnum),
};
static_assert(i0 == 0);

// [meta.unary.prop.query]
static_assert(rank(^^int) == 0);
static_assert(rank(^^int[2][3]) == 2);
static_assert(rank(^^int[][4]) == 2);
static_assert(extent(^^int[2][3]) == 2);
static_assert(extent(^^int[2][3], 1) == 3);
static_assert(extent(^^int[2][3], 2) == 0);
static_assert(extent(^^int[][4]) == 0);
static_assert(extent(^^int[][4], 1) == 4);
static_assert(extent(^^int) == 0);

// type_order: a total order, the same for aliases.
static_assert(type_order(^^int, ^^int) == 0);
static_assert(type_order(^^int, ^^Defined) != 0);
static_assert((type_order(^^int, ^^long) < 0) == (type_order(^^long, ^^int) > 0));
static_assert(type_order(^^DefinedAlias, ^^Defined) == 0);

// A trait whose precondition does not hold, and a reflection that is not a
// type.
static_assert(is_empty_type(^^Incomplete)); // expected-error {{not an integral constant expression}}
// expected-note@*:* {{'std::meta::is_empty_type' cannot be applied to 'Incomplete'}}
static_assert(is_constructible_type(^^Incomplete, {^^int})); // expected-error {{not an integral constant expression}}
// expected-note@*:* {{'std::meta::is_constructible_type' cannot be applied to 'Incomplete', 'int'}}
static_assert(is_same_type(^^int, ^^var)); // expected-error {{not an integral constant expression}}
// expected-note@*:* {{expected a reflection of a type}}
static_assert(rank(^^var) == 0); // expected-error {{not an integral constant expression}}
// expected-note@*:* {{expected a reflection of a type}}
// expected-note@*:* 0+ {{in call to}}
