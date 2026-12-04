// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-new-constant-interpreter -fsyntax-only -verify %s

// Without -fdecorators '@' is not a token of C++ (T4-DEC).

@d struct S {}; // expected-error {{expected unqualified-id}}
