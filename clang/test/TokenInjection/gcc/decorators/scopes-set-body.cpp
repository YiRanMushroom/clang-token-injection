// Converted from gcc/testsuite/g++.dg/decorators/scopes-set-body.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// X2 decorators — decorated classes in scopes other than a namespace
// (ported to the open entity: add_members, set_initializer, set_body):
// nested classes and local classes get a member from their decorator and
// new default member initializers from the members' own decorators while
// they are open; two decorators on a local class; a decorated member
// function declared without a definition gets a body

#include <meta>

using namespace std::meta;

consteval decorator_result with_next(info) {
  return add_members(^^{ int next() const { return v + 1; } });
}
// A member's initializer is changed by its own decorator only.
consteval decorator_result init41(info m) {
  set_initializer(m, ^^{ = 41 });
  return keep();
}

struct Outer {
  @with_next struct Inner {
    @init41 int v;
  };
  Inner member;                        // usable by later members
  int get() const { return member.next(); }
};

int local_use() {
  int captured = 1;
  @with_next struct Local {
    @init41 int v;
  };
  return Local{}.next() + captured - 1;
}

// Two decorators on a local class: plus_one runs first and adds w, which
// with_next's next() does not touch.
consteval decorator_result plus_one(info) {
  return add_members(^^{ int w = 1; });
}
int local_chain() {
  @with_next @plus_one struct L2 { @init41 int v; };
  return L2{}.w + L2{}.next() - 2;    // 1 + 42 - 2
}

// A member function declared in the class: the decorator defines it.
consteval decorator_result doubled(info f) {
  set_body(f, ^^{ { return 2 * base; } });
  return keep();
}
struct WithMember {
  int base = 21;
  @doubled int value() const;
};

int main() {
  if (Outer{}.get() != 42) __builtin_abort();
  if (local_use() != 42) __builtin_abort();
  if (local_chain() != 41) __builtin_abort();
  if (WithMember{}.value() != 42) __builtin_abort();
}
