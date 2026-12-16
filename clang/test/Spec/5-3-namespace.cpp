// recon/spec/behavior.md 5.3, the namespace example: add_module_export of a
// namespace of this module unit exports the namespace and every declaration
// in it that export could be written on, nested namespaces included; the
// others (an unnamed namespace, an internal name, members of classes) are
// left as they are, with no error.

// REQUIRES: cxx-stdlib
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %{cc} --precompile -Xclang -verify gen.cppm -o gen.pcm
// RUN: %{cc} -fsyntax-only -Xclang -verify -fmodule-file=gen=gen.pcm user.cpp

//--- gen.cppm
// expected-no-diagnostics
module;
#include <meta>
using namespace std::meta;
export module gen;
namespace g {
int a();
namespace in { struct T { int m; }; }
template <class U> U twice(U u) { return u + u; }
enum Color { red, green };
static int hidden() { return 0; }
namespace { int anon; }
extern "C++" { int linked(); }
using in::T;
}
consteval { add_module_export(^^g); }      // g, g::a, g::in and g::in::T are exported
static_assert(is_exported(^^g::a) && is_exported(^^g::in::T) &&
              is_exported(^^g::twice) && is_exported(^^g::Color));
// extern "C++" declarations are attached to the global module: is_exported
// is false for them, but they are visible to importers (user.cpp).
static_assert(!is_exported(^^g::hidden));
static_assert(!is_exported(^^g::in::T::m));

//--- user.cpp
import gen;
int u1 = g::a();
g::in::T t{1};
int u2 = g::twice(2);
g::Color c = g::green;
int u3 = g::linked();
g::T t2{2};
int u4 = g::hidden(); // expected-error {{no member named 'hidden' in namespace 'g'}}
