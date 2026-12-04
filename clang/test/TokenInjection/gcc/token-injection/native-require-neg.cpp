// Converted from gcc/testsuite/g++.dg/token-injection/native-require-neg.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fnative-macro-path=/nonexistent/tin-a -Xclang -fnative-macro-path=/nonexistent/tin-b -fsyntax-only -Xclang -verify %s
// std::meta::require_native_library: a library that is not found, a path
// instead of a name.

#include <meta>

consteval { std::meta::require_native_library ("tin_no_such_lib"); } // expected-error-re {{native macro library 'tin_no_such_lib' ('libtin_no_such_lib{{.}}so') not found}}
// expected-note@-1 {{searched: /nonexistent/tin-a, /nonexistent/tin-b}}
consteval { std::meta::require_native_library ("dir/libx.so"); } // expected-error-re {{'dir/libx{{.}}so' is not a library name}}
consteval { std::meta::require_native_library (""); } // expected-error {{'' is not a library name}}
