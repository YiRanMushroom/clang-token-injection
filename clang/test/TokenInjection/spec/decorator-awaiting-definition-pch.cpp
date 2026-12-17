// FIX-HOOKS-SERIALIZE: what waits for a definition (on_finalize of a class
// declaration that is not a definition, 9.3; on_definition; define_outside
// no longer waits, review [3.8]) survives a PCH: the definition in the translation unit that
// uses it runs them. Through a chained PCH that defines the class, they run
// there, and not again in the translation unit (that would be a
// redefinition).

// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify text.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -x c++-header decl.h -o decl.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify -include-pch decl.pch use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -x c++-header -include-pch decl.pch defs.h -o defs.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify -include-pch defs.pch checks.cpp

//--- decl.h
#include <meta>
using namespace std::meta;
consteval void fin(info c) { queue_injection(^^{ constexpr unsigned fin_size = sizeof(\(c)); }); }
consteval decorator_result d(info) { return on_finalize(^^fin); }
consteval void def(info) { queue_injection(^^{ constexpr bool defined_h = true; }); }
consteval decorator_result od(info) { return on_definition(^^def); }
@d struct L;
@od int h();

//--- defs.h
struct L { int a, b; };
int h() { return 1; }

//--- checks.h
static_assert(fin_size == sizeof(L));
static_assert(defined_h);

//--- text.cpp
// expected-no-diagnostics
#include "decl.h"
#include "defs.h"
#include "checks.h"

//--- use.cpp
// expected-no-diagnostics
#include "defs.h"
#include "checks.h"

//--- checks.cpp
// expected-no-diagnostics
#include "checks.h"
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -verify text.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -x c++-header decl.h -o decl.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -verify -include-pch decl.pch use.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -x c++-header -include-pch decl.pch defs.h -o defs.pch
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -verify -include-pch defs.pch checks.cpp
