// Converted from gcc/testsuite/g++.dg/decorators/scopes.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// X2 decorators — decorated classes in scopes other than a namespace: nested classes and local classes, at their closing braces while they are open (the members they add are usable by later members and statements); decorated member functions.  The decorator that gave a declared member function a body is in scopes-needs-set_body.C.

#include <meta>

using result = std::meta::decorator_result;

// Adds next() and the number of data members it saw.
consteval auto with_next(std::meta::info cls) -> result {
  int n = nonstatic_data_members_of(cls, std::meta::access_context::unchecked()).size();
  return std::meta::add_members(^^{
    int next() const { return v + 1; }
    enum { count = \(std::meta::reflect_constant(n)) };
  });
}

struct Outer {
  @with_next struct Inner {
    int v = 41;
  };
  Inner member;                        // usable by later members
  int get() const { return member.next(); }
};

int local_use() {
  int captured = 1;
  @with_next struct Local {
    int v = 41;
  };
  return Local{}.next() + captured - 1;
}

// Two decorators on a local class: the second sees what the first added.
consteval auto plus_one(std::meta::info) -> result {
  return std::meta::add_members(^^{ int w = 1; });
}
int local_chain() {
  @plus_one @with_next struct L2 { int v = 40; };
  static_assert(L2::count == 2);      // v and w
  return L2{}.w + L2{}.next();
}

// A member function: the decorator runs on the member of the open class.
struct tag { int v; };
consteval auto noted(std::meta::info f) -> result {
  if (!is_function(f) || identifier_of(parent_of(f)) != "WithMember")
    throw "not the member function";
  std::meta::annotate(f, std::meta::reflect_constant(tag{2}));
  return std::meta::keep();
}
struct WithMember {
  int base = 21;
  @noted int value() const { return 2 * base; }
};
static_assert(std::meta::extract<tag>(annotations_of_with_type(^^WithMember::value, ^^tag)[0]).v == 2);

int main() {
  if (Outer{}.get() != 42) __builtin_abort();
  if (local_use() != 42) __builtin_abort();
  if (local_chain() != 42) __builtin_abort();
  if (WithMember{}.value() != 42) __builtin_abort();
}
