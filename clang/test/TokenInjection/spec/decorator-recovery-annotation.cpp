// TOOL-CLANGD (clangd --check on Spec/4-5-6): recovery from a decorator whose
// name is not declared skips the rest of the decorated declaration; a token
// annotated by the failed parse (std::string) is skipped, not taken for a
// keyword.

// RUN: %clang_cc1 -std=c++26 -fdecorators -fsyntax-only -verify %s

@gtl::d std::string f() {   // expected-error {{use of undeclared identifier 'gtl'}}
}
import text;
