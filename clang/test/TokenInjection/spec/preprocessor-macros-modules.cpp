// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection --precompile -Xclang -verify legacy.cppm -o legacy.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection --precompile -Xclang -verify plain.cppm -o plain.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection --precompile -Xclang -verify -fmodule-file=legacy=legacy.pcm user.cppm -o user.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -fmodule-file=legacy=legacy.pcm -fmodule-file=plain=plain.pcm -fmodule-file=user=user.pcm use.cpp
// A module that keeps no macro definitions carries none: the preprocessor
// parts its reflections refer to are a record of their own.
// RUN: llvm-bcanalyzer --dump --disable-histogram legacy.pcm | FileCheck %s --check-prefix=KEPT
// RUN: llvm-bcanalyzer --dump --disable-histogram plain.pcm | FileCheck %s --check-prefix=NONE
// KEPT: <PREPROCESSOR_PARTS
// NONE-NOT: <PREPROCESSOR_PARTS

// Spec 3.9 across modules: a library module keeps the macro definitions of
// a header in its global module fragment and exports macros that forward to
// preprocess; importers need none of the header's preprocessor macros.

//--- legacy.h
#define DECLARE_HANDLE(T) struct T##_handle { T *p; const char *n = #T; };
#define STR_L(x) STR_L_(x)
#define STR_L_(x) #x
#define WHERE_L __FILE__ ":" STR_L(__LINE__)
#define NEXT __COUNTER__
#define LEGACY_ONLY 1
#define SUM(first, ...) (first __VA_OPT__(+) __VA_ARGS__)

//--- legacy.cppm
module;
#include <meta>
#include <gtl/preprocessor>
#include "legacy.h"
export module legacy;
using seq = std::meta::token_sequence;

export constexpr auto legacy_macros = macro_definitions_of(std::meta::current_preprocessor_context());
export constexpr auto legacy_ctx = std::meta::current_preprocessor_context();  // line 9
export constexpr auto legacy_macros_again = legacy_macros;

// gtl::import_macro: function-like, object-like, variadic; exported.
consteval { queue_injection(gtl::import_macro(legacy_macros, "DECLARE_HANDLE", "declare_handle2", {.exported = true})); }
consteval { queue_injection(gtl::import_macro(legacy_macros, "LEGACY_ONLY", "legacy_only", {.exported = true})); }
consteval { queue_injection(gtl::import_macro(legacy_macros, "SUM", "sum", {.exported = true})); }
consteval { queue_injection(gtl::import_macro(legacy_macros, "SUM", "local_sum")); }
static_assert(local_sum!(1, 2) == 3);

@std::meta::macro
export consteval seq declare_handle(seq, seq args) {
  auto user = std::meta::current_preprocessor_context();          // the importer's call
  return std::meta::preprocess(legacy_macros, translation_unit_of(user), evaluation_place_of(user),
                               std::meta::tokenize("DECLARE_HANDLE") + ^^{ (\(args)) });
}
@std::meta::macro
export consteval seq where_l(seq, seq) {
  auto user = std::meta::current_preprocessor_context();
  return std::meta::preprocess(legacy_macros, translation_unit_of(user), evaluation_place_of(user),
                               std::meta::tokenize("WHERE_L"));
}
// expected-no-diagnostics

//--- plain.cppm
module;
#include <meta>
#include "legacy.h"
export module plain;
export constexpr int plain_value = 1;
// expected-no-diagnostics

//--- user.cppm
// A module that uses the forwarding macros (the tokenize and macro buffers
// made while it is compiled are written to its own module file).
module;
#include <meta>
export module user;
import legacy;
struct Pipe;
export declare_handle2!(Pipe)
export constexpr const char *user_where = where_l!();
// expected-no-diagnostics

//--- use.cpp
#include <meta>
#include <string_view>
import legacy;
import plain;
import user;
using std::meta::tokenize;

#ifdef DECLARE_HANDLE
#error a named module exports no preprocessor macros
#endif

struct Window;
declare_handle!(Window)              // struct Window_handle { Window *p; const char *n = "Window"; };
static_assert(std::string_view(Window_handle{}.n) == "Window");

#line 30 "use.cpp"
constexpr std::string_view w = where_l!();
static_assert(w == "use.cpp:30");

// The kept values keep their meaning in the importer; a part is written
// once, however many reflections refer to it, and stays the same part.
static_assert(legacy_macros_again == legacy_macros);
static_assert(preprocess(legacy_macros, {}, {}, tokenize("LEGACY_ONLY")) == tokenize("1"));
static_assert(preprocess(macro_definitions_of(legacy_ctx), {}, evaluation_place_of(legacy_ctx),
                         tokenize("WHERE_L")) == tokenize("\"legacy.cppm\" \":\" \"9\""));

// The macros gtl::import_macro declared.
struct Door;
declare_handle2!(Door)
static_assert(std::string_view(Door_handle{}.n) == "Door");
static_assert(std::string_view(Pipe_handle{}.n) == "Pipe");
static_assert(std::string_view(user_where) == "user.cppm:9");
static_assert(legacy_only!() == 1);
static_assert(sum!(1, 2) == 3);
static_assert(sum!(4) == 4);
// The counter of the module's translation unit goes on from where it stood.
constexpr auto ltu = translation_unit_of(legacy_ctx);
static_assert(preprocess(legacy_macros, ltu, {}, tokenize("NEXT NEXT")) == tokenize("0 1"));
static_assert(preprocess(legacy_macros, ltu, {}, tokenize("NEXT")) == tokenize("2"));
// This translation unit's counter is its own.
static_assert(__COUNTER__ == 0);
// expected-no-diagnostics
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support --precompile -Xclang -verify legacy.cppm -o legacy.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support --precompile -Xclang -verify plain.cppm -o plain.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support --precompile -Xclang -verify -fmodule-file=legacy=legacy.pcm user.cppm -o user.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -fmodule-file=legacy=legacy.pcm -fmodule-file=plain=plain.pcm -fmodule-file=user=user.pcm use.cpp
// RUN: llvm-bcanalyzer --dump --disable-histogram legacy.pcm | FileCheck %s --check-prefix=KEPT
// RUN: llvm-bcanalyzer --dump --disable-histogram plain.pcm | FileCheck %s --check-prefix=NONE
