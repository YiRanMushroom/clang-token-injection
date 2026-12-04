// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
// expected-no-diagnostics

// display_string_of of an object reflection names the designated object, not
// its address, with qualified names wherever it is displayed (the GCC fork:
// lib::g, lib::t.lib::T::a[1], cp.P::p). A pointer value keeps the &.

consteval bool eq(const char *a, const char *b) {
  while (*a && *a == *b)
    ++a, ++b;
  return *a == *b;
}
consteval bool display_is(decltype(^^int) r, const char *s) {
  return eq(__builtin_meta_display_string_of(r), s);
}
#define OBJ(x) __builtin_meta_reflect_object(x)

namespace lib {
int g;
struct B { int b; };
struct T : B { int a[3]; int m; static int s; };
T t;
int T::s;
} // namespace lib
struct U { lib::T x; };
U u;
int arr[2][2];
struct P { int p; };
constexpr P cp{1};

static_assert(display_is(OBJ(lib::g), "lib::g"));
static_assert(display_is(OBJ(lib::t.a[1]), "lib::t.lib::T::a[1]"));
static_assert(display_is(OBJ(lib::t.m), "lib::t.lib::T::m"));
static_assert(display_is(OBJ(lib::T::s), "lib::T::s"));
static_assert(display_is(OBJ(u.x.a[2]), "u.U::x.lib::T::a[2]"));
static_assert(display_is(OBJ(arr[1][0]), "arr[1][0]"));
static_assert(display_is(OBJ(arr[1]), "arr[1]"));
static_assert(display_is(OBJ(cp.p), "cp.P::p"));
static_assert(display_is(OBJ(cp), "cp"));
// A member of a base: the member is qualified by its own class (GCC also
// spells the base subobject: lib::t.lib::T::lib::B.lib::B::b).
static_assert(display_is(OBJ(lib::t.b), "lib::t.lib::B::b"));
static_assert(display_is(__builtin_meta_reflect_constant(&lib::g), "&lib::g"));

namespace lib {
void f() {
  static int loc;
  // A function-local object is written unqualified, as GCC.
  static_assert(display_is(OBJ(loc), "loc"));
}
} // namespace lib
