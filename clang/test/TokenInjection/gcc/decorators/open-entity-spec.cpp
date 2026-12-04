// Converted from gcc/testsuite/g++.dg/decorators/open-entity-spec.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Decorators on the open entity, class templates: decorators after the
// template-head run on each specialization while it is open (during its
// instantiation, before it is completed): they see its members with the
// arguments substituted, and add_members goes into that specialization
// only (it may name the template parameters).  Decorators of members of
// the class template run on the members of each specialization, and their
// on_class_completing metafunctions join its work queue; on_instantiation
// (from a decorator before the template-head) runs there too.

#include <meta>
#include <type_traits>

using info = std::meta::info;
using namespace std::meta;

consteval decorator_result typed(info c) {
  if (is_complete_type(c))
    throw "complete already";
  auto ms = nonstatic_data_members_of(c, access_context::unchecked());
  if (ms.size() != 1)
    throw "members not visible";
  return add_members(^^{
    using value_type = \(type_of(ms[0]));
    static constexpr bool big = sizeof(T) > 4;
    int extra = 0;
  });
}

template <class T>
@typed struct Box { T v; };

static_assert(std::is_same_v<Box<char>::value_type, char>);
static_assert(std::is_same_v<Box<double>::value_type, double>);
static_assert(!Box<char>::big && Box<double>::big);
static_assert(sizeof(Box<int>) == 2 * sizeof(int));

// Member decorators per specialization; their on_class_completing adds a
// member to the open specialization.
consteval decorator_result add_size(info c) {
  return add_members(^^{ static constexpr int count = \(std::meta::reflect_constant(int (nonstatic_data_members_of (c, access_context::unchecked()).size()))); });
}
consteval decorator_result counted(info) { return on_class_completing(^^add_size); }

template <class T>
struct Pair {
  @counted T a;
  T b;
};
static_assert(Pair<int>::count == 2);
static_assert(Pair<char>::count == 2);

// on_instantiation from a decorator before the template-head: runs on each
// open specialization and may add members.
consteval decorator_result add_tag(info c) {
  return add_members(^^{ static constexpr int tag = sizeof(T); });
}
consteval decorator_result per_spec(info) { return on_instantiation(^^add_tag); }

@per_spec template <class T> struct Tagged { T t; };
static_assert(Tagged<char>::tag == 1);
static_assert(Tagged<long long>::tag == 8);

int main() {
  Box<int> b{4};
  Pair<int> p{1, 2};
  Tagged<int> t{3};
  return b.v + b.extra + p.a + p.b + t.t - 10;
}
