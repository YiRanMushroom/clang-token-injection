// Spec 7.3, 9.2, 2.2 (DECO-3): tokens injected into a namespace whose block
// in this module was written 'export namespace' are exported only if written
// with export (or inside export { }): by queue_injection(^^ns, ...) and by
// define_outside(tokens, ^^ns). Written in the block itself, they are.
// Both modes.

// REQUIRES: cxx-stdlib
// DEFINE: %{cc} = %clangxx %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %{cc} --precompile m.cppm -o m.pcm
// RUN: %{cc} -fmodule-file=m=m.pcm -fsyntax-only -Xclang -verify use.cpp
// RUN: %{cc} -fexperimental-macro-support --precompile m.cppm -o mp.pcm
// RUN: %{cc} -fexperimental-macro-support -fmodule-file=m=mp.pcm -fsyntax-only -Xclang -verify use.cpp

//--- m.cppm
module;
#include <meta>
export module m;
using namespace std::meta;
export namespace other { int written = 0; }
consteval { queue_injection(^^other, ^^{ inline int qi = 1; export inline int qe = 2; }); }
consteval { queue_injection(^^other, ^^{ export { inline int qb = 3; } }); }
consteval decorator_result into(info c) {
  return define_outside(^^{ inline int \(id("in_", identifier_of(c))) = 5; }, ^^::other);
}
@into export struct I { };
export namespace other {
  consteval { queue_injection(^^other, ^^{ inline int open = 4; }); }
}
static_assert(is_exported(^^other::written));
static_assert(!is_exported(^^other::qi));
static_assert(is_exported(^^other::qe));
static_assert(is_exported(^^other::qb));
static_assert(!is_exported(^^other::in_I));
static_assert(is_exported(^^other::open));

//--- use.cpp
import m;
int a = other::written + other::qe + other::qb + other::open;
int b = other::qi;   // expected-error {{declaration of 'qi' must be imported from module 'm' before it is required}}
                     // expected-note@m.cppm:* {{declaration here is not visible}}
                     // expected-note@m.cppm:6 {{in token sequence injected here}}
int c = other::in_I; // expected-error {{declaration of 'in_I' must be imported from module 'm' before it is required}}
                     // expected-note@m.cppm:* {{declaration here is not visible}}
                     // expected-note@m.cppm:11 {{in token sequence injected here}}
