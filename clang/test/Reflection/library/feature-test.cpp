// R4: the library feature-test macros of <meta>: defined with a standard library
// (its containers back members_of and define_static_array), not without one.
//
// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s
// RUN: %if cxx-stdlib %{ %clang %{cxx-stdlib} -std=c++26 -freflection -fsyntax-only -Xclang -verify -DSTDLIB %s %}
// expected-no-diagnostics

#include <meta>

#ifdef STDLIB
static_assert(__cpp_lib_reflection == 202603L);
static_assert(__cpp_lib_define_static == 202506L);
#else
#ifdef __cpp_lib_reflection
#error "__cpp_lib_reflection without a library"
#endif
#ifdef __cpp_lib_define_static
#error "__cpp_lib_define_static without a library"
#endif
#endif
