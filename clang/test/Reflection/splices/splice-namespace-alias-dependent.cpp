// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
//
// A namespace alias whose target is a dependent splice (R2B-NSALIAS-DEP), as
// the GCC fork: the XPlusY case of bloomberg/clang-p2996
// clang/test/Reflection/splice-namespaces.cpp, and ours. A use of the alias
// in the template is the dependent splice qualifier; instantiation makes the
// alias of the designated namespace.

using info = decltype(^^int);

namespace myns {
  namespace inner { constexpr int z = 3; }
  constexpr int x = 2;
}
namespace other {
  namespace inner { constexpr int z = 30; }
  constexpr int x = 20;
}

template <info R>
consteval int XPlusY() {
  namespace Alias = [:R:];
  namespace ReAlias = Alias;
  return ReAlias::x + Alias::inner::z;
}
static_assert(XPlusY<^^myns>() == 5);
static_assert(XPlusY<^^other>() == 50);

template <info R> struct Holder {
  static consteval int get() {
    namespace A = [:R:];
    return A::x;
  }
};
static_assert(Holder<^^myns>::get() == 2);

// A reflection of the alias is a reflection of the instantiated alias (GCC
// gives the reflection of the namespace itself here, unlike for a
// non-dependent alias: recorded as a divergence).
template <info R> consteval info reflect_alias() {
  namespace A = [:R:];
  return ^^A;
}
static_assert(reflect_alias<^^myns>() != ^^myns);
static_assert([:reflect_alias<^^myns>():]::x == 2);

template <info R> void use_directive() {
  namespace A = [:R:];
  using namespace A; // expected-error {{splice in a using-directive cannot be dependent}}
}

template <info R> int not_a_namespace() {
  namespace A = [:R:]; // expected-error {{cannot splice a type reflection as a namespace}}
  return 0;
}
int i = not_a_namespace<^^int>(); // expected-note {{in instantiation of function template specialization}}
