//===--- macros.h - Native metafunctions of the example -------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The declarations a translation unit needs to call the functions of the
// macro library with std::meta::native_call; the library itself is given
// with -fnative-macro-lib= (CMake: target_native_macros).
//
// Two interfaces, told apart by the declaration:
//
//  - text:        std::meta::native_result fn(const char *text)
//    The source text of the argument in; {true, text of the result tokens}
//    or {false, message} out. The library owns both strings; the compiler
//    copies them as soon as the function returns.
//
//  - structured:  tin_result fn(const tin_api *, tin_seq args, tin_seq *out)
//    (token_injection_native.h). The argument as a token sequence handle,
//    entity tokens included; questions about reflections through the table
//    of C functions; a result sequence that may contain entity tokens.
//
// The library is ordinary run-time code. It is compiled without reflection,
// so it declares the two-member result struct itself.
//
//===----------------------------------------------------------------------===//

#ifndef EXAMPLE_MACROS_H
#define EXAMPLE_MACROS_H

#if __has_include(<meta>) && defined(__cpp_impl_reflection)
#include <meta>
using native_result = std::meta::native_result;
#else
struct native_result {
  bool ok;
  const char *text;
};
#endif

#include <token_injection_native.h>

// Text interface.

// "path" -> one string literal with the content of the file, or a failure
// "embed_file: cannot open path". extern "C": found by its plain name.
extern "C" native_result embed_file(const char *text);

// a b c -> int get_a() const { return a; } ... C++ linkage: found by its
// mangled name.
native_result make_getters(const char *text);

// Structured interface, on the C table.

// \(^^C) -> for each non-static data member m of the class C a getter
// get_m() and a setter set_m(v); the type of m is an entity token, so it
// names the type from any scope.
extern "C" tin_result make_accessors(const tin_api *api, tin_seq args,
                                     tin_seq *result);

// a b c -> a warning at a, an error at b and a note at c, where they are
// written.
extern "C" tin_result report_second(const tin_api *api, tin_seq args,
                                    tin_seq *result);

// The error paths: needs version 99 of the table; uses an invalid handle.
extern "C" tin_result needs_v99(const tin_api *api, tin_seq args,
                                tin_seq *result);
extern "C" tin_result bad_handle(const tin_api *api, tin_seq args,
                                 tin_seq *result);

// Structured interface, through the C++ layer token_injection_native.hpp.

// \(^^C) -> field_names, field_count and for_each_field(f) for the class
// C (the member in this->m is an entity token). For \(^^int) it fails with
// "reflection 'int' is not a class type".
tin_result describe_fields(const tin_api *api, tin_seq args, tin_seq *result);

// "path" -> the content of the file as one string literal; the file becomes
// a dependency of the translation unit (-MD). A file that cannot be opened
// is an error at the string literal.
tin_result read_text(const tin_api *api, tin_seq args, tin_seq *result);

// Version 2 of the table: \(^^C) \(^^S<int, 3>) \(^^E) \(^^D) \(^^geo2::P)
// -> constexpr facts computed with std::meta functions by name (v2.cpp).
tin_result v2_facts(const tin_api *api, tin_seq args, tin_seq *result);

// Version 3 of the table: \(^^lib::square) \(^^lib::twice) -> constexpr
// facts computed by calling functions given as reflections (v3.cpp).
tin_result v3_facts(const tin_api *api, tin_seq args, tin_seq *result);

// Wire types: \(std::meta::wire_token(s)) for a geo3::shape s (wire.hpp) ->
// facts about wire round trips (wire.cpp).
tin_result wire_facts(const tin_api *api, tin_seq args, tin_seq *result);

#endif // EXAMPLE_MACROS_H
