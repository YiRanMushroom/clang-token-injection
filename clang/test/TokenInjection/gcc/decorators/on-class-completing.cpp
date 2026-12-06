// Converted from gcc/testsuite/g++.dg/decorators/on-class-completing.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// on_class_completing: a decorator of a member attaches a metafunction that runs at the closing brace of the class, before it is completed, with a reflection of the class (all members are declared); its add_members are appended to the class; several run in member declaration order.  @count_me marks members and adds  static constexpr int n  once (a guard); @getter adds a getter for a data member; in a class template per specialization

#include <meta>
#include <string_view>

using namespace std::meta;

struct counted_tag { };
struct getter_tag { };

consteval bool has_member(info cls, std::string_view name) {
  for (info m : members_of(cls, access_context::unchecked()))
    if (has_identifier(m) && identifier_of(m) == name)
      return true;
  return false;
}

consteval decorator_result add_count(info cls) {
  if (has_member(cls, "n"))
    return keep();
  int k = 0;
  for (info m : members_of(cls, access_context::unchecked()))
    if (!annotations_of_with_type(m, ^^counted_tag).empty())
      ++k;
  return add_members(^^{ static constexpr int n = \(std::meta::reflect_constant(k)); });
}

consteval decorator_result count_me(info m) {
  annotate(m, reflect_constant(counted_tag{}));
  return on_class_completing(^^add_count);
}

consteval decorator_result add_getters(info cls) {
  token_sequence ts;
  for (info m : nonstatic_data_members_of(cls, access_context::unchecked()))
    if (!annotations_of_with_type(m, ^^getter_tag).empty()
	&& !has_member(cls, std::string("get_") + std::string(identifier_of(m))))
      ts += ^^{ \(type_of(m)) \(id("get_", identifier_of(m)))() const { return \(id(identifier_of(m))); } };
  return add_members(ts);
}

consteval decorator_result getter(info m) {
  annotate(m, reflect_constant(getter_tag{}));
  return on_class_completing(^^add_getters);
}

struct W {
  @count_me void a() { }
  @count_me int b() const { return n; }   // n: declared at the closing brace
  void unmarked();
  @count_me static int c() { return 3; }
  @getter int x_ = 5;
  @getter double y_ = 1.5;
};

static_assert(W::n == 3);

template <class T>
struct Box {
  @count_me T get() const { return v; }
  @count_me void set(T x) { v = x; }
  @getter T v{};
};

static_assert(Box<int>::n == 2);
static_assert(Box<long>::n == 2);

int main() {
  W w;
  Box<long> b;
  b.set(9);
  if (w.b() != 3 || w.get_x_() != 5 || w.get_y_() != 1.5 || b.get_v() != 9)
    __builtin_abort();
}
