// R4: the library feature-test macros of <meta>: defined with a standard library
// (its containers back members_of and define_static_array), not without one.
// With libstdc++ (FIX-R-FTM): the library's own macros, which it defines from
// the language macros and __builtin_is_structural, as with GCC.
//
// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// RUN: %if cxx-stdlib %{ %clang %{cxx-stdlib} -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only -Xclang -verify -DSTDLIB %s %}
// expected-no-diagnostics

#include <meta>

#ifdef STDLIB
#include <type_traits>
#include <version>
static_assert(__cpp_lib_reflection == 202603L);
static_assert(__cpp_lib_define_static == 202506L);
static_assert(__cpp_lib_is_structural == 202603L);
static_assert(__cpp_lib_constexpr_exceptions == 202502L);
struct Structural { int a; };
class NotStructural { int a; };
static_assert(std::is_structural_v<Structural> && !std::is_structural_v<NotStructural>);
static_assert(std::is_reflection_v<std::meta::info>);
#else
#ifdef __cpp_lib_reflection
#error "__cpp_lib_reflection without a library"
#endif
#ifdef __cpp_lib_define_static
#error "__cpp_lib_define_static without a library"
#endif
#endif
