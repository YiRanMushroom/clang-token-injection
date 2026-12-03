// G5 type transformations: the result is the reflection of the transformed
// type, not of an alias of it.

// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter

#include <meta>

using namespace std::meta;

using Int = int;
using CInt = const int;
enum E : unsigned short { e0 };
enum class EC : long long { a };
struct S {};

// [meta.trans.cv]
static_assert(remove_const(^^const int) == ^^int);
static_assert(remove_const(^^const volatile int) == ^^volatile int);
static_assert(remove_volatile(^^const volatile int) == ^^const int);
static_assert(remove_cv(^^const volatile int) == ^^int);
static_assert(remove_cv(^^CInt) == ^^int);
static_assert(remove_cv(^^const int *) == ^^const int *);
static_assert(add_const(^^int) == ^^const int);
static_assert(add_const(^^Int) == ^^const int);
static_assert(add_volatile(^^const int) == ^^const volatile int);
static_assert(add_cv(^^int) == ^^const volatile int);
static_assert(add_const(^^int[3]) == ^^const int[3]);
static_assert(add_const(^^int &) == ^^int &);
static_assert(add_cv(^^void()) == ^^void());

// [meta.trans.ref]
static_assert(remove_reference(^^int &) == ^^int);
static_assert(remove_reference(^^const int &&) == ^^const int);
static_assert(add_lvalue_reference(^^int) == ^^int &);
static_assert(add_lvalue_reference(^^int &&) == ^^int &);
static_assert(add_lvalue_reference(^^void) == ^^void);
static_assert(add_rvalue_reference(^^int) == ^^int &&);
static_assert(add_rvalue_reference(^^int &) == ^^int &);

// [meta.trans.sign]
static_assert(make_signed(^^unsigned int) == ^^int);
static_assert(make_signed(^^const unsigned char) == ^^const signed char);
static_assert(make_unsigned(^^long) == ^^unsigned long);
static_assert(make_unsigned(^^E) == ^^unsigned short);

// [meta.trans.arr]
static_assert(remove_extent(^^int[2][3]) == ^^int[3]);
static_assert(remove_extent(^^int[]) == ^^int);
static_assert(remove_extent(^^int) == ^^int);
static_assert(remove_all_extents(^^int[2][3]) == ^^int);

// [meta.trans.ptr]
static_assert(remove_pointer(^^int *const) == ^^int);
static_assert(remove_pointer(^^int) == ^^int);
static_assert(add_pointer(^^int &) == ^^int *);
static_assert(add_pointer(^^void() const) == ^^void() const);

// [meta.trans.other]
static_assert(remove_cvref(^^const int &) == ^^int);
static_assert(decay(^^int[3]) == ^^int *);
static_assert(decay(^^const int &) == ^^int);
static_assert(decay(^^int(int)) == ^^int (*)(int));
static_assert(underlying_type(^^E) == ^^unsigned short);
static_assert(underlying_type(^^EC) == ^^long long);

// Not aliases: an alias reflection differs from what it aliases.
static_assert(^^Int != ^^int);
static_assert(remove_cv(^^const Int) == ^^int);
static_assert(!is_type_alias(remove_cv(^^const Int)));
static_assert(!is_type_alias(remove_reference(^^Int &)));
static_assert(!is_type_alias(add_const(^^Int)));

// A transformation that is ill-formed, and a reflection that is not a type.
static_assert(make_signed(^^bool) == ^^bool); // expected-error {{not an integral constant expression}}
// expected-note@*:* {{'std::meta::make_signed' cannot be applied to 'bool'}}
static_assert(underlying_type(^^S) == ^^S); // expected-error {{not an integral constant expression}}
// expected-note@*:* {{'std::meta::underlying_type' cannot be applied to 'S'}}
static_assert(remove_cv(^^e0) == ^^int); // expected-error {{not an integral constant expression}}
// expected-note@*:* {{expected a reflection of a type}}
// expected-note@*:* 0+ {{in call to}}
