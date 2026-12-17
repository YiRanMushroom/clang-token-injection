// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify=in -Xclang -verify-ignore-unexpected=note %s -DUSE_IN
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify=k -Xclang -verify-ignore-unexpected=note %s -DUSE_K

// Spec 12.4: a member class, and a member enumeration with a decorated
// enumerator, run their decorators when their own definition is
// instantiated; an unscoped member enumeration comes with its class. A
// decorator that asks for the value of a static data member gets it.
#include <meta>
using namespace std::meta;
// The error is at the throw (spec 2.1); the note says which entity ran it.
consteval decorator_result boom(info c) { throw exception(u8"boom ran", c); }   // expected-error {{boom ran}} in-error 2 {{boom ran}} k-error 2 {{boom ran}}
consteval decorator_result chkv(info c) { if (extract<int>(constant_of(c)) != 4) throw exception(u8"wrong value", c); return keep(); }
template <class T> struct E {
  @boom struct In { };          // in-note {{the exception is about 'In'}}
  enum class K { @boom a };     // k-note {{the exception is about 'a'}}
  @chkv static constexpr int v = sizeof(T);
};
E<int> e;                       // In and K are not instantiated
static_assert(E<int>::v == 4);
#ifdef USE_IN
E<int>::In i;
#endif
#ifdef USE_K
auto k = E<int>::K::a;
#endif
template <class T> struct U { enum { @boom u }; };   // expected-note {{the exception is about 'u'}} in-note {{the exception is about 'u'}} k-note {{the exception is about 'u'}}
U<int> uu;
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify=in -Xclang -verify-ignore-unexpected=note %s -DUSE_IN
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify=k -Xclang -verify-ignore-unexpected=note %s -DUSE_K
