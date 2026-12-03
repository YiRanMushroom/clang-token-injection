// Converted from gcc/testsuite/g++.dg/decorators/proto-is-separate.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// X2 decorators on the open entity — there is no prototype: the reflection a decorator gets is the real class, so interpolated into add_members it names the class itself, and the types of the members written in the class are about the class itself (formerly: the prototype was a type of its own).

#include <meta>
#include <type_traits>

using std::meta::info;
using result = std::meta::decorator_result;

// A reflection of the class interpolated into the added members.
consteval result with_self(info cls) {
  return std::meta::add_members(^^{
    using self_type = \(cls);
    \(cls)* other = nullptr;
    static \(cls) make() { return {}; }
  });
}
@with_self struct Node {
  Node* next;
  int value;
};
static_assert(std::is_same_v<Node::self_type, Node>);
static_assert(std::is_same_v<decltype(Node::other), Node*>);
static_assert(std::is_same_v<decltype(Node::make()), Node>);
static_assert(std::is_same_v<decltype(Node::next), Node*>);

// The types of the members written in the class mention the class itself:
// type_of gives them, and they may be used to add more members.
consteval result check_types(info cls) {
  for (auto m : nonstatic_data_members_of(cls, std::meta::access_context::unchecked()))
    if (identifier_of(m) == "next" && type_of(m) != add_pointer(cls))
      throw "the member does not point to the class";
  return std::meta::keep();
}
consteval result copy_types(info cls) {
  std::meta::token_sequence body = ^^{ };
  for (auto m : nonstatic_data_members_of(cls, std::meta::access_context::unchecked()))
    body += ^^{ \(type_of(m)) \(std::meta::id("copy_", identifier_of(m))) {}; };
  return std::meta::add_members(body);
}
@check_types @copy_types struct List { List* next; List** back; int v; };
static_assert(std::is_same_v<decltype(List::copy_next), List*>);
static_assert(std::is_same_v<decltype(List::copy_back), List**>);
static_assert(std::is_same_v<decltype(List::copy_v), int>);

// Member functions likewise: return_type_of of `Shape* clone()` is Shape*.
consteval result fns_by_reflection(info cls) {
  std::meta::token_sequence body = ^^{ };
  for (auto m : members_of(cls, std::meta::access_context::unchecked())) {
    if (not is_function(m) or is_special_member_function(m) or not has_identifier(m)) continue;
    body += ^^{ \(return_type_of(m)) \(std::meta::id(identifier_of(m), "_again"))(); };
  }
  return std::meta::add_members(body);
}
@fns_by_reflection struct Shape {
  Shape* clone();
};
static_assert(std::is_same_v<decltype(std::declval<Shape&>().clone_again()), Shape*>);

// What a decorator annotates is the class itself.
struct tag { int v; };
consteval result tagged(info cls) {
  std::meta::annotate(cls, std::meta::reflect_constant(tag{7}));
  return std::meta::keep();
}
@tagged struct Tagged { };
static_assert(std::meta::extract<tag>(annotations_of_with_type(^^Tagged, ^^tag)[0]).v == 7);
