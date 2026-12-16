// Spec 11.1, 11.5, 7.5 (DECO-7): replace works on a namespace, an inline
// namespace and a namespace alias like on any other entity (only discard is
// refused for a namespace): the written block is thrown away, the tokens
// declare the same namespace (or alias) in its place. Both modes.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
#include <meta>
using namespace std::meta;
consteval decorator_result rns(info) { return replace(^^{ namespace RN { int rep = 1; } }); }
@rns namespace RN { int orig = 0; }
int t1 = RN::rep;
int t2 = RN::orig; // expected-error {{no member named 'orig' in namespace 'RN'}}
consteval decorator_result kns(info) { return replace(^^{ inline namespace KN { int krep = 1; } }); }
@kns inline namespace KN { }
int t3 = krep;
namespace Other { int o = 2; }
namespace Q { int q = 3; }
consteval decorator_result ral(info) { return replace(^^{ namespace RA = Other; }); }
@ral namespace RA = Q;
int t4 = RA::o;
consteval decorator_result wrong(info) { return replace(^^{ struct WN { }; }); }
@wrong namespace WN { } // expected-error {{the tokens of 'replace' must begin with a declaration of 'WN' of the same kind}}
