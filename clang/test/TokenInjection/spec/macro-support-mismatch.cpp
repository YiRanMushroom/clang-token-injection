// recon/spec/behavior.md 3a: the permissive version of the language
// (-fexperimental-macro-support) and the restrictive one are two languages:
// a module or a precompiled header built in one cannot be used in the other,
// either way, and the error names both. Modules from a module cache are
// built for each version apart, so one cache serves both.

// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection \
// RUN:   -fexperimental-macro-support -emit-module-interface m.cppm -o mx.pcm
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection \
// RUN:   -emit-module-interface m.cppm -o m.pcm
// RUN: not %clang_cc1 -std=c++26 -freflection -ftoken-injection \
// RUN:   -fmodule-file=m=mx.pcm -fsyntax-only use.cpp 2>&1 | FileCheck %s --check-prefix=PERM
// RUN: not %clang_cc1 -std=c++26 -freflection -ftoken-injection \
// RUN:   -fexperimental-macro-support -fmodule-file=m=m.pcm -fsyntax-only use.cpp 2>&1 \
// RUN:   | FileCheck %s --check-prefix=RESTR
// PERM: error: precompiled file 'mx.pcm' is for the permissive version of the language (built with -fexperimental-macro-support), but this compilation is the restrictive version (without it)
// RESTR: error: precompiled file 'm.pcm' is for the restrictive version of the language (built without -fexperimental-macro-support), but this compilation is the permissive version (with it)

// The same for a precompiled header.
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection \
// RUN:   -fexperimental-macro-support -emit-pch -x c++-header p.h -o px.pch
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection \
// RUN:   -emit-pch -x c++-header p.h -o p.pch
// RUN: not %clang_cc1 -std=c++26 -freflection -ftoken-injection \
// RUN:   -include-pch px.pch -fsyntax-only usep.cpp 2>&1 | FileCheck %s --check-prefix=PCH-PERM
// RUN: not %clang_cc1 -std=c++26 -freflection -ftoken-injection \
// RUN:   -fexperimental-macro-support -include-pch p.pch -fsyntax-only usep.cpp 2>&1 \
// RUN:   | FileCheck %s --check-prefix=PCH-RESTR
// PCH-PERM: error: precompiled file '{{.*}}px.pch' is for the permissive version
// PCH-RESTR: error: precompiled file '{{.*}}p.pch' is for the restrictive version

// One module cache, both versions.
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fmodules \
// RUN:   -fimplicit-module-maps -fmodules-cache-path=%t/cache -I %t \
// RUN:   -fexperimental-macro-support -fsyntax-only usec.cpp
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fmodules \
// RUN:   -fimplicit-module-maps -fmodules-cache-path=%t/cache -I %t \
// RUN:   -fsyntax-only usec.cpp
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fmodules \
// RUN:   -fimplicit-module-maps -fmodules-cache-path=%t/cache -I %t \
// RUN:   -fexperimental-macro-support -fsyntax-only usec.cpp

//--- m.cppm
export module m;
export int f() { return 1; }

//--- use.cpp
import m;
int g = f();

//--- p.h
inline int h() { return 2; }

//--- usep.cpp
int k = h();

//--- module.modulemap
module c { header "c.h" }

//--- c.h
inline int c() { return 3; }

//--- usec.cpp
#include "c.h"
int v = c();
