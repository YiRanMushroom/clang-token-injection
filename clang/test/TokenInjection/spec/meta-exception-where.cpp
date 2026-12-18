// REQUIRES: cxx-stdlib
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -fno-color-diagnostics -fno-caret-diagnostics %s 2>&1 | FileCheck %s --implicit-check-not=__throw_meta_exception --implicit-check-not=__trait

// Spec 2.1: an escaping std::meta::exception is reported at its where(), the
// location the thrower gave (by default where it was constructed), with its
// what() as the message; when its from() names an entity, a note points at
// it. The notes of the call stack leave out frames in system headers.
#include <meta>
using namespace std::meta;

// The spec's example (b taken from members_of: '^^S::b' is an access error
// outside S): where() is the member, from() the member too (no note at the
// same place).
consteval void check(info m) {
  if (!is_public(m)) throw std::meta::exception(u8"must be public", m, source_location_of(m));
}
struct S { int a; private: int b; };
consteval { check(nonstatic_data_members_of(^^S, access_context::unchecked())[1]); }
// CHECK:      meta-exception-where.cpp:[[@LINE-2]]:32: error: must be public
// CHECK-NEXT: meta-exception-where.cpp:[[@LINE-2]]:13: note: in call to 'check(^^S::b)'

// where() names the member; from() names the decorator: a note there.
struct Tag { int v; };
consteval decorator_result checked(info c) {
  for (info m : nonstatic_data_members_of(c, access_context::unchecked()))
    if (type_of(m) == ^^Tag)
      throw exception(u8"member is not serializable", ^^checked, source_location_of(m));
  return keep();
}
@checked struct Label {
  int n;
  Tag tag;
};
// CHECK:      meta-exception-where.cpp:[[@LINE-2]]:7: error: member is not serializable
// CHECK-NEXT: meta-exception-where.cpp:[[@LINE-11]]:28: note: the exception is about 'checked', declared here
// CHECK-NEXT: meta-exception-where.cpp:[[@LINE-6]]:2: note: in call to 'checked(^^Label)'

// The default where(): where the exception was constructed.
consteval decorator_result boom(info c) { throw exception(u8"boom ran", c); }
@boom int x;
// CHECK:      meta-exception-where.cpp:[[@LINE-2]]:49: error: boom ran
// CHECK-NEXT: meta-exception-where.cpp:[[@LINE-2]]:11: note: the exception is about 'x', declared here
// CHECK-NEXT: meta-exception-where.cpp:[[@LINE-3]]:2: note: in call to 'boom(^^x)'

// A failing <meta> query: at the user's call, without <meta>'s own frames.
consteval decorator_result only_enums(info r) {
  if (is_enum_type(r)) return keep();
  return keep();
}
@only_enums int f();
// CHECK:      meta-exception-where.cpp:[[@LINE-4]]:7: error: reflection does not represent a type
// CHECK-NEXT: meta-exception-where.cpp:[[@LINE-5]]:7: note: in call to 'is_enum_type(^^f)'
// CHECK-NEXT: meta-exception-where.cpp:[[@LINE-3]]:2: note: in call to 'only_enums(^^f)'
// An injected member: where() and from() name it; the error is at the member,
// with the levels of its injection, and no note repeats the place (review O12a).
struct T {
  int a;
  consteval { queue_injection(^^{ private: int b; }); }
};
consteval { check(nonstatic_data_members_of(^^T, access_context::unchecked())[1]); }
// CHECK:      meta-exception-where.cpp:[[@LINE-3]]:3: error: must be public
// CHECK-NEXT: meta-exception-where.cpp:[[@LINE-4]]:48: note: expanded from here
// CHECK-NEXT: meta-exception-where.cpp:[[@LINE-5]]:3: note: in token sequence injected here
// CHECK-NEXT: meta-exception-where.cpp:[[@LINE-4]]:13: note: in call to 'check(^^T::b)'
// where() names an injected member; from() names the decorator: the error
// is at the member, with the levels of its injection, and a note at the
// decorator (GAP-META-EXCEPTION-WHERE-OTHER-ENTITY).
consteval decorator_result checked2(info c) {
  for (info m : nonstatic_data_members_of(c, access_context::unchecked()))
    if (type_of(m) == ^^Tag)
      throw exception(u8"injected member is not serializable", ^^checked2, source_location_of(m));
  return keep();
}
@checked2 struct Label2 {
  int a;
  consteval { queue_injection(^^{ Tag t; }); }
};
// CHECK:      meta-exception-where.cpp:[[@LINE-2]]:3: error: injected member is not serializable
// CHECK-NEXT: meta-exception-where.cpp:[[@LINE-3]]:39: note: expanded from here
// CHECK-NEXT: meta-exception-where.cpp:[[@LINE-4]]:3: note: in token sequence injected here
// CHECK-NEXT: meta-exception-where.cpp:[[@LINE-13]]:28: note: the exception is about 'checked2', declared here
// CHECK-NEXT: meta-exception-where.cpp:[[@LINE-8]]:2: note: in call to 'checked2(^^Label2)'
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -fno-color-diagnostics -fno-caret-diagnostics %s 2>&1 | FileCheck %s --implicit-check-not=__throw_meta_exception --implicit-check-not=__trait
