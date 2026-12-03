// Converted from gcc/testsuite/g++.dg/decorators/is-inline.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// std::meta::is_inline: inline variables (also constexpr static data
// members), inline functions (declared inline, defined in their class,
// constexpr, consteval, defaulted in their class, deleted), inline
// namespaces; variable and function templates by their pattern; false for
// other variables, functions, namespaces and for other reflections; inside
// decorators, before the body or initializer is parsed.

#include <meta>

using info = std::meta::info;
using namespace std::meta;

// Variables.
inline int iv;
int nv;
constexpr int cv = 1;
static int sv;
static_assert(is_inline(^^iv));
static_assert(!is_inline(^^nv));
static_assert(!is_inline(^^cv));
static_assert(!is_inline(^^sv));

// Functions.
inline void fi();
void fn();
constexpr int fc() { return 1; }
consteval int fe() { return 1; }
void fd() = delete;
static_assert(is_inline(^^fi));
static_assert(!is_inline(^^fn));
static_assert(is_inline(^^fc));
static_assert(is_inline(^^fe));
static_assert(is_inline(^^fd));

struct S {
  static inline int a;
  static constexpr int b = 1;
  static const int c = 1;
  static int d;
  int field;
  void defined() { }
  void declared();
  S() = default;
  S(const S &);
  void later();
  S &operator=(const S &) = default;
  void gone() = delete;
};
inline void S::later() { }
void S::declared() { }
static_assert(is_inline(^^S::a));
static_assert(is_inline(^^S::b));
static_assert(!is_inline(^^S::c));
static_assert(!is_inline(^^S::d));
static_assert(!is_inline(^^S::field));
static_assert(is_inline(^^S::defined));
static_assert(!is_inline(^^S::declared));
static_assert(is_inline(^^S::later));
static_assert(is_inline(^^S::operator=));
static_assert(is_inline(^^S::gone));

// Namespaces.
inline namespace in { }
namespace nn { }
static_assert(is_inline(^^in));
static_assert(!is_inline(^^nn));

// Templates: by the pattern.
template <class T> inline T tv = T();
template <class T> T tnv = T();
template <class T> constexpr T tf() { return T(); }
template <class T> void tnf() { }
static_assert(is_inline(^^tv));
static_assert(!is_inline(^^tnv));
static_assert(is_inline(^^tf));
static_assert(!is_inline(^^tnf));
static_assert(is_inline(^^tv<int>));
static_assert(is_inline(^^tf<int>));

// Other reflections: false.
static_assert(!is_inline(^^int));
static_assert(!is_inline(^^S));
static_assert(!is_inline(std::meta::reflect_constant(1)));

// Inside decorators, before the body or the initializer is parsed.
consteval decorator_result yes(info r) {
  if (!is_inline(r)) throw "not inline";
  return keep();
}
consteval decorator_result no(info r) {
  if (is_inline(r)) throw "inline";
  return keep();
}
@yes inline int df() { return 1; }
@yes constexpr int dc() { return 1; }
@no int dn() { return 1; }
@yes inline int dv = 1;
@no int dnv = 1;
struct M {
  @yes static inline int a = 1;
  @yes static constexpr int b = 2;
  @no static const int c = 3;
  @yes int f() { return 1; }
  @no int g();
};
