// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fsyntax-only -verify %s

// A call whose callee is a builtin named in parentheses (winbase.h:
// (InterlockedIncrement64)(p)): the callee has no type yet, and the lookup of
// raw-bracket operator macros (3.6) skips it.
long long next(long long volatile *p) { return (_InterlockedIncrement64)(p); } // expected-warning {{implicitly declaring library function}} expected-note {{include the header <intrin.h>}}
int absolute(int v) { return (__builtin_abs)(v); }
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fsyntax-only -verify %s
