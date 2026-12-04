// Converted from gcc/testsuite/g++.dg/decorators/exit-alias.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators %s -o %t
// RUN: %t
// X2 decorators exit — @m using T = ...;: the decorator runs on the alias after its declaration and adds a second alias next to it (define_outside at namespace scope; for a member alias, an on_class_completing metafunction of the enclosing class); the case that changed the alias is in exit-alias-needs-remove.C

#include <meta>
#include <type_traits>

using namespace std::meta;

consteval decorator_result with_pointer(info a) {
  if (not is_type_alias(a))
    throw "not an alias";
  return define_outside(^^{
    using \(id(identifier_of(a), "_ptr")) = \(a)*;
  });
}

@with_pointer using Index = int;
static_assert(std::is_same_v<Index, int>);
static_assert(std::is_same_v<Index_ptr, int*>);

// A member alias: the pointer alias is added to the class, which is still
// open, by a metafunction of its work queue.
template <info A>
consteval decorator_result add_ptr(info) {
  return add_members(^^{ using \(id(identifier_of(A), "_ptr")) = \(A)*; });
}
consteval decorator_result with_member_pointer(info a) {
  if (not is_type_alias(a))
    throw "not an alias";
  return on_class_completing(substitute(^^add_ptr, {reflect_constant(a)}));
}
struct S {
  @with_member_pointer using Member = char;
};
static_assert(std::is_same_v<S::Member_ptr, char*>);

int main() {
  Index i = 3;
  Index_ptr p = &i;
  if (*p != 3) __builtin_abort();
}
