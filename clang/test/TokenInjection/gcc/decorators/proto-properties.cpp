// Converted from gcc/testsuite/g++.dg/decorators/proto-properties.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// X2 decorators on the open entity — the decorators of a class run once, at its closing brace, on the real class: a class that lookup finds, whose members declared so far are visible, before it is completed (no layout yet); its member function bodies are parsed after the class is complete (formerly: a complete hidden prototype)

#include <meta>
#include <type_traits>

using std::meta::info;
using result = std::meta::decorator_result;

// Fails the compilation (uncaught exception) unless the class looks right.
consteval result checked(info cls) {
  auto ctx = std::meta::access_context::unchecked();
  if (not is_class_type(cls)) throw "not a class";
  if (is_complete_type(cls)) throw "already complete";
  if (nonstatic_data_members_of(cls, ctx).size() != 2) throw "members missing";
  int functions = 0;
  for (auto m : members_of(cls, ctx))
    if (is_function(m) and has_identifier(m)) ++functions;
  if (functions != 2) throw "member functions missing";
  return std::meta::keep();
}

int helper_seen_by_body() { return 1; }

@checked struct P {
  int a;
  int b = helper_seen_by_body();
  int f() { return a + later(); }       // bodies are parsed after the class is complete
  int later() { return b; }
};
static_assert(sizeof(P) == 2 * sizeof(int));

// The size is not known while the class is open.
consteval result asks_size(info cls) {
  (void) size_of(cls);
  return std::meta::keep();
}
@asks_size struct Open { int x; };      // expected-error {{uncaught exception}}

// identifier_of is the name the user wrote.
consteval result name_check(info cls) {
  if (not has_identifier(cls) or identifier_of(cls) != "Named") throw "unexpected name";
  return std::meta::keep();
}
@name_check struct Named {};

// The class is a member of the scope where the definition was written.
namespace N {
  consteval result in_n(info cls) {
    if (parent_of(cls) != ^^N) throw "unexpected parent";
    return std::meta::keep();
  }
  @in_n struct Q {};
}

// Only the real class exists: one type in the namespace.
namespace M {
  consteval result add_v(info) { return std::meta::add_members(^^{ int v; }); }
  @add_v struct Only {};
  consteval int count_types() {
    int n = 0;
    for (auto m : members_of(^^M, std::meta::access_context::unchecked()))
      if (is_type(m)) ++n;
    return n;
  }
  static_assert(count_types() == 1);
  static_assert(sizeof(Only) == sizeof(int));
}

// The written body is parsed once, as the real class: a friend function
// defined there takes the real class and ADL finds it.
consteval result nothing(info) { return std::meta::keep(); }
@nothing struct Effects {
  static_assert(sizeof(int) >= 2);
  friend constexpr int befriended(Effects*) { return 1; }
  using self_alias = Effects;
};
int e1 = befriended(static_cast<Effects*>(nullptr));
static_assert(std::is_same_v<Effects::self_alias, Effects>);

// Added members are parsed where the written body was: same lookup
// context, with the class's own members.
constexpr int at_namespace_scope = 5;
consteval result uses_context(info) {
  return std::meta::add_members(^^{ int v = at_namespace_scope; int w = v; });
}
@uses_context struct Ctx {};
static_assert(Ctx{}.w == 5);
