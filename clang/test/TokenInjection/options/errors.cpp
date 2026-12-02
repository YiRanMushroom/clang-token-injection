// The token injection options need C++26 (the diagnostic names the spelling that
// was written, e.g. the alias -fmetaclass), and decorators are not available in
// Objective-C or Objective-C++.

// RUN: not %clang_cc1 -std=c++23 -ftoken-injection -fsyntax-only %s 2>&1 | FileCheck --check-prefix=CXX23 %s
// RUN: not %clang_cc1 -std=c++23 -fmetaclass -fsyntax-only %s 2>&1 | FileCheck --check-prefix=CXX23-DEC %s
// CXX23: error: '-ftoken-injection' requires '-std=c++26' or later
// CXX23-DEC: error: '-fmetaclass' requires '-std=c++26' or later

// RUN: not %clang_cc1 -std=c++26 -x objective-c++ -fdecorators -fsyntax-only %s 2>&1 | FileCheck --check-prefix=OBJC %s
// OBJC: error: '-fdecorators' is not supported in Objective-C or Objective-C++

// RUN: not %clang_cc1 -std=c++26 -fmacro-lookup=bogus -fsyntax-only %s 2>&1 | FileCheck --check-prefix=LOOKUP %s
// LOOKUP: error: invalid value 'bogus' in '-fmacro-lookup=bogus'
