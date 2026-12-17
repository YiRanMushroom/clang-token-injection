// recon/spec/behavior.md 5.4a: members_of of a namespace also gives its
// using-declarations, one reflection each, in declaration order with the
// other members; is_using_declaration tells them apart. display_string_of
// (the using-declaration in its qualified form), identifier_of, is_exported
// and add_module_export take them; the other is_... predicates are false;
// every other query throws. A using-enum-declaration is one too: it has no
// identifier, and add_module_export exports the enumerators it brings in.

// REQUIRES: cxx-stdlib
// DEFINE: %{cc} = %clangxx %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %{cc} -fsyntax-only -Xclang -verify members.cpp
// RUN: %{cc} --precompile m.cppm -o m.pcm
// RUN: %{cc} -fmodule-file=m=m.pcm -fsyntax-only -Xclang -verify use.cpp

//--- members.cpp
#include <meta>
#include <string>
using namespace std::meta;

struct G {};
namespace A {
int x;
void f(int);
void f(double);
struct S {};
int operator+(G, G);
namespace in { int deep; }
} // namespace A
namespace B {
int a;
using A::x;
using A::f;
extern "C++" { using A::S; }
using A::operator+;
int b;
using A::in::deep;
} // namespace B
using ::A::x;

consteval std::string kinds(info ns) {
  std::string s;
  for (info m : members_of(ns, access_context::unchecked())) {
    if (is_namespace(m))
      continue;
    s += is_using_declaration(m) ? "U:" : "-:";
    s += has_identifier(m) ? identifier_of(m) : std::string_view("?");
    s += " ";
  }
  return s;
}
static_assert(kinds(^^B) == "-:a U:x U:f U:S U:? -:b U:deep ");

consteval info nth_using(info ns, int i) {
  for (info m : members_of(ns, access_context::unchecked()))
    if (is_using_declaration(m) && i-- == 0)
      return m;
  return {};
}
static_assert(display_string_of(nth_using(^^B, 0)) == "using A::x");
static_assert(display_string_of(nth_using(^^B, 3)) == "using A::operator+");
static_assert(display_string_of(nth_using(^^B, 4)) == "using A::in::deep");
static_assert(display_string_of(nth_using(^^::, 0)) == "using ::A::x");
static_assert(nth_using(^^B, 0) == nth_using(^^B, 0) && nth_using(^^B, 0) != nth_using(^^B, 1));
// Predicates are false for it; not in a module, it is not exported.
static_assert(!is_variable(nth_using(^^B, 0)) && !is_function(nth_using(^^B, 1)) &&
              !is_type(nth_using(^^B, 2)) && !has_internal_linkage(nth_using(^^B, 0)));
static_assert(!is_exported(nth_using(^^B, 0)));

// A using enum.
namespace C {
enum class E { e0, e1 };
}
namespace D2 {
using enum C::E;
int after;
}
static_assert(kinds(^^D2) == "U:? -:after ");
static_assert(is_using_declaration(nth_using(^^D2, 0)) &&
              display_string_of(nth_using(^^D2, 0)) == "using enum C::E" &&
              !has_identifier(nth_using(^^D2, 0)) && !is_namespace(nth_using(^^D2, 0)));
constexpr auto ue = identifier_of(nth_using(^^D2, 0)); // expected-error {{must be initialized by a constant expression}}
// expected-note@* {{has_identifier false}}

// A class's using-declarations are not given.
struct Base { int m; };
struct D : Base { using Base::m; };
static_assert([] consteval {
  for (info m : members_of(^^D, access_context::unchecked()))
    if (is_using_declaration(m))
      return false;
  return true;
}());

// Every other operation throws: what it names may be an overload set.
constexpr auto t = type_of(nth_using(^^B, 0));   // expected-error {{must be initialized by a constant expression}}
// expected-note@* 1+ {{}}

//--- m.cppm
module;
#include <meta>
export module m;
namespace impl { export constexpr int f(int i) { return i; } constexpr int f(long l) { return 2; } struct T { int v = 3; }; }
export namespace api { int g() { return 4; } }
namespace api { using impl::f; using impl::T; int h(); }
namespace impl { enum class Color { red, green }; }
namespace api { using enum impl::Color; }

static_assert(!is_exported(members_of(^^api, std::meta::access_context::current())[1]));
consteval {
  for (auto r : members_of(^^api, std::meta::access_context::current()))
    if (is_using_declaration(r)) std::meta::add_module_export(r);   // export using impl::f; export using impl::T;
}
static_assert(is_exported(members_of(^^api, std::meta::access_context::current())[1]));
static_assert(display_string_of(members_of(^^api, std::meta::access_context::current())[1]) == "using impl::f");
static_assert(identifier_of(members_of(^^api, std::meta::access_context::current())[1]) == "f");
static_assert(display_string_of(members_of(^^api, std::meta::access_context::current())[4]) == "using enum impl::Color");
static_assert(is_exported(members_of(^^api, std::meta::access_context::current())[4]));

//--- use.cpp
import m;
static_assert(api::f(1) == 1 && api::f(1L) == 2);
api::T t;
int i = api::g();
auto c = api::green;   // the enumerators using enum brought in
static_assert(static_cast<int>(api::red) == 0);
int j = api::h();   // expected-error {{}}
// expected-note@* 0+ {{}}
