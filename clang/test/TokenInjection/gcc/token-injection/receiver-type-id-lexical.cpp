// Converted from gcc/testsuite/g++.dg/token-injection/receiver-type-id-lexical.C by dg2lit.py
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fproc-macro -fmacro-lookup=lexical -I %S/Inputs -fsyntax-only -verify -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// receiver-type-id.C under -fmacro-lookup=lexical.
#include "receiver-type-id.C"
