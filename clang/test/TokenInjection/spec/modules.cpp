// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators --precompile other.cppm -o other.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators --precompile -fmodule-file=other=other.pcm lib.cppm -o lib.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators --precompile -fmodule-file=other=other.pcm m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators --precompile -fmodule-file=other=other.pcm rx.cppm -o rx.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -fmodule-file=other=other.pcm errors.cppm -Xclang -verify -Xclang -verify-ignore-unexpected=note
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -fmodule-file=other=other.pcm -fmodule-file=lib=lib.pcm -fmodule-file=m=m.pcm -fmodule-file=rx=rx.pcm user.cpp -Xclang -verify -Xclang -verify-ignore-unexpected=note
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -fmodule-file=other=other.pcm -fmodule-file=rx=rx.pcm user2.cpp -Xclang -verify
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only plain.cpp -Xclang -verify -Xclang -verify-ignore-unexpected=note
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only part.cppm -Xclang -verify -Xclang -verify-ignore-unexpected=note

// recon/spec/behavior.md chapter 5: modules.

//--- other.cppm
export module other;
export int from_other();

//--- lib.cppm
// 5.1: what importers see. 5.3: add_module_export.
module;
#include <meta>
export module lib;
using namespace std::meta;

consteval decorator_result with_id(info c) { return add_members(^^{ int id = 0; }); }
@with_id export struct Widget { };          // completed here, with the member id

export constexpr token_sequence greeting = ^^{ "hello" };
export consteval decorator_result traced(info f) { return keep(); }

int internal_fn();
consteval { add_module_export(^^internal_fn); }     // exported from here on
consteval { add_module_export(^^internal_fn); }     // nothing more happens
static_assert(is_exported(^^internal_fn));
int not_exported();

static_assert(display_string_of(current_module()) == "lib");

//--- rx.cppm
// 5.3: exporting an imported module; what cannot be exported.
module;
#include <meta>
#include <vector>
export module rx;
import other;
using namespace std::meta;
consteval { add_module_export(reflect_module!(other)); }   // as if: export import other;
consteval { add_module_export(reflect_module!(other)); }   // nothing more happens
export int rx_fn();

//--- m.cppm
// 5.4: is_exported.
module;
#include <meta>
export module m;
export import other;
using namespace std::meta;

export int a();
export { int b(); }
int c();
namespace { int d(); }
export struct S { void f(); };
namespace ns { }
export template <class T> int t(T);
template <class T> int u(T);

static_assert( is_exported(^^a));
static_assert( is_exported(^^b));            // inside export { }
static_assert(!is_exported(^^c));            // could have been exported, is not
static_assert(!is_exported(^^d));            // export cannot be written here
static_assert( is_exported(^^S));
static_assert(!is_exported(^^S::f));         // a member cannot be written with export
static_assert( is_exported(^^from_other));   // comes through `export import`
static_assert( is_exported(^^t));
static_assert(!is_exported(^^u));

static_assert(current_module() == current_module());
static_assert(current_module() != info{});

//--- errors.cppm
// 5.3, 5.4: what cannot be exported or asked.
module;
#include <meta>
#include <vector>
export module errors;
import other;
using namespace std::meta;
export int a();
namespace ns { }
namespace { int d(); }
struct S { void f(); };
consteval { add_module_export(^^d); }               // expected-error {{cannot export '(anonymous namespace)::d': it is not a namespace-scope entity of this module}}
consteval { add_module_export(^^S::f); }            // expected-error {{cannot export 'S::f': it is not a namespace-scope entity of this module}}
consteval { add_module_export(^^std::vector); }     // expected-error {{cannot export 'std::vector': it is not a namespace-scope entity of this module}}
consteval { add_module_export(^^from_other); }      // expected-error {{cannot export 'from_other': it is not a namespace-scope entity of this module}}
consteval { add_module_export(current_module()); }  // expected-error {{cannot export module 'errors': this translation unit does not import it}}
constexpr bool e1 = is_exported(^^ns);       // expected-error {{must be initialized by a constant expression}}
constexpr bool e2 = is_exported(^^{ a });    // expected-error {{no matching function}}
// expected-note@*:* {{uncaught exception of type 'std::meta::exception': 'is_exported: a namespace or namespace alias cannot be asked'}}

//--- user.cpp
#include <meta>
Widget early;                               // expected-error {{unknown type name 'Widget'}}
import lib;
import m;
using namespace std::meta;

Widget w;  int i = w.id;                    // importers see the completed class
const char* g = (consteval { queue_injection(greeting); });   // an exported token sequence
@traced void f();                           // an exported decorator
int x = internal_fn();                      // exported by add_module_export
int y = not_exported();                     // expected-error {{undeclared identifier}}

static_assert(is_exported(^^Widget));
static_assert(is_exported(^^a));
static_assert(is_exported(^^internal_fn));
int local();
static_assert(!is_exported(^^local));       // not part of a named module

// 5.2: module reflections.
constexpr auto r = reflect_module!(m);
static_assert(r == reflect_module!(m));
static_assert(r != reflect_module!(lib));
static_assert(display_string_of(r) == "m");
constexpr auto q = reflect_module!(x.y);        // expected-error {{expansion of macro 'reflect_module!' is not a constant expression}}
static_assert(current_module() == info{});     // outside a module unit: null

//--- user2.cpp
// other comes through rx's add_module_export.
// expected-no-diagnostics
import rx;
int a1 = rx_fn() + from_other();

//--- plain.cpp
// 5.3: add_module_export outside a module interface unit.
#include <meta>
using namespace std::meta;
int f();
consteval { add_module_export(^^f); }       // expected-error {{cannot export from this translation unit: it is not a module interface unit}}
static_assert(!is_exported(^^f));

//--- part.cppm
// 5.2: a partition is a unit of its own.
module;
#include <meta>
export module lib2:p;
using namespace std::meta;
static_assert(display_string_of(current_module()) == "lib2:p");
constexpr auto n = identifier_of(current_module());   // expected-error {{must be initialized by a constant expression}}
// expected-note@*:* {{uncaught exception of type 'std::meta::exception': 'reflection with has_identifier false'}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators --precompile other.cppm -o other.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators --precompile -fmodule-file=other=other.pcm lib.cppm -o lib.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators --precompile -fmodule-file=other=other.pcm m.cppm -o m.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators --precompile -fmodule-file=other=other.pcm rx.cppm -o rx.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -fmodule-file=other=other.pcm errors.cppm -Xclang -verify -Xclang -verify-ignore-unexpected=note
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -fmodule-file=other=other.pcm -fmodule-file=lib=lib.pcm -fmodule-file=m=m.pcm -fmodule-file=rx=rx.pcm user.cpp -Xclang -verify -Xclang -verify-ignore-unexpected=note
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -fmodule-file=other=other.pcm -fmodule-file=rx=rx.pcm user2.cpp -Xclang -verify
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only plain.cpp -Xclang -verify -Xclang -verify-ignore-unexpected=note
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only part.cppm -Xclang -verify -Xclang -verify-ignore-unexpected=note
