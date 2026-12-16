// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
//
// Spec 16e: declared_type_of(r) and declared_return_type_of(r) give the type
// as written in the declaration: a type alias (typedef or using) written as
// the whole type is kept, and dealias strips it; otherwise they equal
// type_of(r) and return_type_of(r).
#include <meta>
using namespace std::meta;

// The spec's example, each '&&' split into two assertions: '^^T && x' reads
// 'T &&' as a type.
typedef unsigned VkFlags; typedef VkFlags VkBufferUsageFlags;
struct Info { VkBufferUsageFlags usage; int n; };
VkBufferUsageFlags get(VkFlags all);
static_assert(declared_type_of(^^Info::usage) == ^^VkBufferUsageFlags);
static_assert(type_of(^^Info::usage) == ^^unsigned);
static_assert(dealias(declared_type_of(^^Info::usage)) == ^^unsigned);
static_assert(declared_type_of(^^Info::n) == ^^int);
static_assert(declared_return_type_of(^^get) == ^^VkBufferUsageFlags);
static_assert(declared_type_of(parameters_of(^^get)[0]) == ^^VkFlags);

// Only the outermost written name: const VkFlags is not the alias.
struct Q { const VkFlags c; VkFlags *p; };
static_assert(declared_type_of(^^Q::c) == ^^const unsigned);
static_assert(declared_type_of(^^Q::p) == ^^unsigned *);
static_assert(declared_type_of(^^Q::c) == type_of(^^Q::c));

// A using alias, a variable, an alias named in a namespace and through a
// using-declaration.
using Count = long;
Count total;
static_assert(declared_type_of(^^total) == ^^Count);
static_assert(type_of(^^total) == ^^long);
namespace ns { using Id = short; }
ns::Id ident;
using ns::Id;
Id ident2;
static_assert(declared_type_of(^^ident) == ^^ns::Id);
static_assert(declared_type_of(^^ident2) == ^^ns::Id);
static_assert(dealias(declared_type_of(^^ident2)) == ^^short);

// No alias at the top: the same as type_of / return_type_of.
int plain(int, VkFlags const);
static_assert(declared_return_type_of(^^plain) == return_type_of(^^plain));
static_assert(declared_type_of(parameters_of(^^plain)[0]) == ^^int);
static_assert(declared_type_of(parameters_of(^^plain)[1]) == type_of(parameters_of(^^plain)[1]));
// A function type: as return_type_of.
static_assert(declared_return_type_of(^^VkFlags(int)) == ^^unsigned);
