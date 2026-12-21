// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators --precompile lib.cppm -o lib.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -fmodule-file=lib=lib.pcm user.cpp -Xclang -verify
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only errors.cppm -Xclang -verify -Xclang -verify-ignore-unexpected=note

// recon/spec/behavior.md 5.3, 5.4: add_module_export of an unscoped enum
// exports its enumerators with it (found unqualified, as with export written
// on the enum) and of a namespace; an enumerator and a name with internal
// linkage (an anonymous namespace's) cannot be exported; is_exported of an enumerator is false.
// Exporting an entity in namespaces exports them too, as export written on it
// does: qualified lookup reaches it.

//--- lib.cppm
module;
#include <meta>
export module lib;
using namespace std::meta;
enum color { red, green };
enum class mode { on, off };
namespace tools { export int tool(); }
consteval { add_module_export(^^color); }
consteval { add_module_export(^^mode); }
consteval { add_module_export(^^tools); }
namespace outer::inner { int deep(); }
consteval { add_module_export(^^outer::inner::deep); }
static_assert(is_exported(^^color));
static_assert(!is_exported(^^red));
static_assert(!is_exported(^^mode::on));

//--- user.cpp
// expected-no-diagnostics
import lib;
color c = green;
int g = red;
mode m = mode::off;
int t = tools::tool();
int d = outer::inner::deep();

//--- errors.cppm
module;
#include <meta>
export module errors;
using namespace std::meta;
static int hidden();
namespace { int limit = 3; }
enum flag { up, down };
consteval { add_module_export(^^hidden); } // expected-error {{cannot export 'hidden': it is not a namespace-scope entity of this module that can be exported}}
consteval { add_module_export(^^limit); }  // expected-error {{cannot export '(anonymous namespace)::limit': it is not a namespace-scope entity of this module that can be exported}}
consteval { add_module_export(^^up); }     // expected-error {{cannot export 'up': it is not a namespace-scope entity of this module that can be exported}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators --precompile lib.cppm -o lib.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -fmodule-file=lib=lib.pcm user.cpp -Xclang -verify
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only errors.cppm -Xclang -verify -Xclang -verify-ignore-unexpected=note
