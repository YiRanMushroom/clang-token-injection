// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only -verify %s

// Without -ftoken-injection @ is not a token of C++ (decorators are part of token injection).

@d struct S {}; // expected-error {{expected unqualified-id}}
