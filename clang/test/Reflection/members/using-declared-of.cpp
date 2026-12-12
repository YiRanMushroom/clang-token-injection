// REQUIRES: cxx-stdlib
// RUN: %clangxx %{cxx-stdlib} -std=c++26 -freflection -fsyntax-only -Xclang -verify %s

// std::meta::__using_declared_of (internal; share/gcpp/std.all.cppm uses it,
// recon/spec/behavior.md 5.5): the entities that the using-declarations and
// using-enum-declarations of a namespace name, in declaration order, each
// once, a function for each overload; not those of its inline namespaces.

#include <meta>

namespace A {
int x;
void f(int);
void f(double);
struct S {};
enum E { e1, e2 };
enum class C { c1 };
template <class T> T v;
namespace in { int deep; }
} // namespace A
namespace B {
using A::x;
using A::f;
extern "C++" { using A::S; }
using A::e1;
using enum A::C;
using A::v;
int own;
inline namespace il { using A::in::deep; }
} // namespace B
namespace B { using A::x; using A::E; }

using namespace std::meta;
consteval std::string names(info ns) {
  std::string s;
  for (info m : __using_declared_of(ns)) {
    s += identifier_of(m);
    s += " ";
  }
  return s;
}
static_assert(names(^^B) == "x f f S e1 c1 v E ");
static_assert(names(^^B::il) == "deep ");
static_assert(names(^^A).empty() && names(^^::).empty());
static_assert(__using_declared_of(^^B)[0] == ^^A::x);

consteval { (void)__using_declared_of(^^int); }
// expected-error@-1 {{expected a reflection of a namespace, but got a type}}
// expected-note@* 1+ {{}}
