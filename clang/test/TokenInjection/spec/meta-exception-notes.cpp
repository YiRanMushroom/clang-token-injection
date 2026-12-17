// REQUIRES: cxx-stdlib
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -fno-color-diagnostics %s 2>&1 | FileCheck %s --strict-whitespace

// An escaping std::meta::exception: its message is the error, at its where()
// (its construction), a note at its entity (spec 2.1); then the call stack,
// each call at its caret only, long arguments (the message) as "...".
#include <meta>
#include <string>
using namespace std::meta;
consteval void fail(std::u8string msg, info m) { throw std::meta::exception(msg, m); }
consteval void check(info c) {
  for (info m : nonstatic_data_members_of(c, access_context::unchecked()))
    if (is_pointer_type(type_of(m)))
      fail(
          std::u8string(u8"raw pointer member '") +
              std::u8string(u8identifier_of(m)) +
              u8"' in a managed class; "
              u8"use a handle",
          m);
}
consteval decorator_result managed(info c) {
  check(c);
  return keep();
}
@managed struct S { int *p; };

// CHECK:      meta-exception-notes.cpp:10:56: error: raw pointer member 'p' in a managed class; use a handle
// CHECK:      meta-exception-notes.cpp:25:26: note: the exception is about 'p', declared here
// CHECK:      meta-exception-notes.cpp:14:7: note: in call to 'fail(..., ^^S::p)'
// CHECK-NEXT:    14 |       fail(
// CHECK-NEXT:       |       ^{{$}}
// CHECK-NEXT: meta-exception-notes.cpp:22:3: note: in call to 'check(^^S)'
// CHECK-NEXT:    22 |   check(c);
// CHECK-NEXT:       |   ^{{$}}
// CHECK-NEXT: meta-exception-notes.cpp:25:2: note: in call to 'managed(^^S)'
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -fno-color-diagnostics %s 2>&1 | FileCheck %s --strict-whitespace
