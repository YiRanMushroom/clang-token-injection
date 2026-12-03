// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fexperimental-new-constant-interpreter \
// RUN:   -x c++-header %t/pch.h -o %t/pch.h.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fexperimental-new-constant-interpreter \
// RUN:   -include-pch %t/pch.h.pch -fsyntax-only -Xclang -verify %t/use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fexperimental-new-constant-interpreter \
// RUN:   --precompile %t/M.cppm -o %t/M.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fexperimental-new-constant-interpreter \
// RUN:   -fmodule-file=M=%t/M.pcm -fsyntax-only -Xclang -verify %t/use-module.cpp

// Reflection values of every kind and reflection-valued template arguments
// through a precompiled header and a named module. The values of constexpr
// variables are serialized (ASTRecordWriter::AddVarDeclInit) and taken by the
// reader as they are: re-evaluating an initializer there would run without
// Sema and at another point of the program, which a reflection query cannot
// do (the counts below would change: more members are declared after the
// header).

//--- decls.h
namespace N {
int v;
void fn(int prm);
template <class T> struct TT {};
struct B {};
struct D : B {};
enum E { e1 };
} // namespace N
namespace NA = N;
using Alias = int;
constexpr auto ctx = std::meta::access_context::unchecked();

constexpr std::meta::info r_null{};
constexpr std::meta::info r_type = ^^int;
constexpr std::meta::info r_alias = ^^Alias;
constexpr std::meta::info r_decl = ^^N::v;
constexpr std::meta::info r_enum = ^^N::e1;
constexpr std::meta::info r_ns = ^^N;
constexpr std::meta::info r_nsa = ^^NA;
constexpr std::meta::info r_global = ^^::;
constexpr std::meta::info r_tmpl = ^^N::TT;
constexpr std::meta::info r_value = std::meta::reflect_constant(42);
constexpr std::meta::info r_object = std::meta::reflect_object(N::v);
constexpr std::meta::info r_param = std::meta::parameters_of(^^N::fn)[0];
constexpr std::meta::info r_base = std::meta::bases_of(^^N::D, ctx)[0];
constexpr std::meta::info r_member = std::meta::members_of(^^N, ctx)[0];
constexpr std::meta::info r_dms =
    std::meta::data_member_spec(^^int, {.name = "q", .bit_width = 3});
constexpr std::size_t n_members = std::meta::members_of(^^N, ctx).size();
struct Pair { std::meta::info a, b; };
constexpr Pair pair{^^N::B, std::meta::bases_of(^^N::D, ctx)[0]};

template <std::meta::info R> struct Holder {
  static constexpr std::meta::info r = R;
};
inline Holder<^^int> h_int; // instantiated in the writer
template <std::meta::info R>
constexpr auto members_arr = std::define_static_array(std::meta::members_of(R, ctx));
inline constexpr std::size_t n_arr = members_arr<^^N>.size(); // instantiated in the writer
template <std::meta::info R> constexpr int tag = 1;
template <> constexpr int tag<^^N::fn> = 2;

//--- pch.h
#include <meta>
#include "decls.h"

//--- M.cppm
module;
#include <meta>
export module M;
export {
#include "decls.h"
}

//--- checks.h
using namespace std::meta;
namespace N { int later; } // after the header: not counted in n_members
static_assert(r_null == info{});
static_assert(r_type == ^^int);
static_assert((r_alias == ^^Alias) && is_type_alias(r_alias));
static_assert(r_decl == ^^N::v);
static_assert(r_enum == ^^N::e1);
static_assert((r_ns == ^^N) && (r_nsa == ^^NA) && is_namespace_alias(r_nsa));
static_assert(r_global == ^^::);
static_assert(r_tmpl == ^^N::TT);
static_assert(r_value == reflect_constant(42));
static_assert(r_object == reflect_object(N::v));
static_assert(r_param == parameters_of(^^N::fn)[0]);
static_assert(identifier_of(r_param) == "prm");
static_assert(r_base == bases_of(^^N::D, ctx)[0]);
static_assert(type_of(r_base) == ^^N::B);
static_assert(r_member == ^^N::v);
static_assert(r_dms == data_member_spec(^^int, {.name = "q", .bit_width = 3}));
static_assert(n_members == 6);
static_assert(members_of(^^N, ctx).size() == 7);
static_assert((pair.a == ^^N::B) && (pair.b == r_base));

static_assert(Holder<^^int>::r == ^^int);
static_assert(Holder<^^N::v>::r == ^^N::v); // instantiated in the reader
static_assert(__is_same(decltype(h_int), Holder<^^int>));
static_assert(!__is_same(decltype(h_int), Holder<^^long>));
static_assert((tag<^^N::fn> == 2) && (tag<^^int> == 1));
// A span into the array of define_static_array (a consteval-only value that
// holds no reflection itself), instantiated in the writer.
static_assert(members_arr<^^N>.size() == 6);
static_assert(members_arr<^^N>[0] == ^^N::v);

//--- use.cpp
// expected-no-diagnostics
#include "checks.h"

//--- use-module.cpp
// expected-no-diagnostics
#include <meta>
import M;
#include "checks.h"
