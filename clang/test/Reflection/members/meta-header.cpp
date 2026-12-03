// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
// expected-no-diagnostics

// The G3 part of the resource <meta> without a standard library: the scalar
// queries and the access_context shell (the vector<info> queries need
// <vector>).

#include <meta>

namespace N {
struct S { int m; };
template <class T> struct TS {};
} // namespace N
namespace A = N;

using std::meta::info;

static_assert(std::meta::type_of(^^N::S::m) == ^^int);
static_assert(std::meta::parent_of(^^N::S) == ^^N);
static_assert(std::meta::has_parent(^^N));
static_assert(!std::meta::has_parent(^^::));
static_assert(std::meta::dealias(^^A) == ^^N);
static_assert(std::meta::template_of(^^N::TS<int>) == ^^N::TS);
static_assert(std::meta::has_template_arguments(^^N::TS<int>));

static_assert(std::meta::access_context::unchecked().scope() == info{});
static_assert(std::meta::access_context::unchecked().designating_class() ==
              info{});
static_assert(std::meta::access_context::unprivileged().scope() == ^^::);
