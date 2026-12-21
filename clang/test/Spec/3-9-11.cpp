// recon/spec/behavior.md 3.9, example 11: a library module keeps the macro definitions of a header and exports macros that forward to preprocess; importers need none of the header's preprocessor macros.

// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -I. --precompile -Xclang -verify legacy.cppm -o legacy.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -fmodule-file=legacy=legacy.pcm use.cpp

//--- legacy.h
#define DECLARE_HANDLE(T) struct T##_handle { T *p; const char *n = #T; };

//--- legacy.cppm
// expected-no-diagnostics
module;
// Added: the two headers the module uses.
#include <meta>
#include <gtl/preprocessor>
#include <legacy.h>                  // #define DECLARE_HANDLE(T) struct T##_handle { T *p; const char *n = #T; };
export module legacy;
using seq = std::meta::token_sequence;
using namespace std::meta;
constexpr auto legacy_macros = macro_definitions_of(std::meta::current_preprocessor_context());

@std::meta::macro
export consteval seq declare_handle(seq, seq args) {
  auto user = std::meta::current_preprocessor_context();          // the importer's call
  return std::meta::preprocess(legacy_macros, translation_unit_of(user), evaluation_place_of(user),
                               std::meta::tokenize("DECLARE_HANDLE") + ^^{ (\(args)) });
}

// the same macro under another name, written with the helper:
consteval { queue_injection(gtl::import_macro(legacy_macros, "DECLARE_HANDLE", "declare_handle2", {.exported = true})); }

//--- use.cpp
// expected-no-diagnostics
#include <string_view>
#include <type_traits>
// an importer:
import legacy;
struct Window;
declare_handle!(Window)              // struct Window_handle { Window *p; const char *n = "Window"; };
struct Door;
declare_handle2!(Door)               // struct Door_handle { Door *p; const char *n = "Door"; };

static_assert(std::is_same_v<decltype(Window_handle::p), Window *>);
static_assert(std::is_same_v<decltype(Window_handle::n), const char *>);
static_assert(std::string_view(Window_handle{}.n) == "Window");
static_assert(std::is_same_v<decltype(Door_handle::p), Door *>);
static_assert(std::is_same_v<decltype(Door_handle::n), const char *>);
static_assert(std::string_view(Door_handle{}.n) == "Door");
// Importers need none of the header's preprocessor macros.
#ifdef DECLARE_HANDLE
#error a named module exports no preprocessor macros
#endif
