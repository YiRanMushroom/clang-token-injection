// Converted from gcc/testsuite/g++.dg/decorators/basic.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// X2 decorators — @m struct Name { }: m(^^Name) runs on the real class while it is open (at the closing brace, before it is completed) and returns a std::meta::decorator_result; add_members parses members into it at once, define_outside declares things after it (open-entity design; results that dropped members or the class are in basic-needs-remove.C)

#include <meta>
#include <type_traits>

using namespace std::meta;

// Adds members, whatever the class has.
consteval decorator_result fixed(info) {
  return add_members(^^{
    int x = 1;
    int y = 2;
    constexpr int sum() const { return x + y; }
    static constexpr int dims = 2;
  });
}

// Counts the written data members (the class is open: they are all
// declared) and adds a member function.
consteval decorator_result with_count(info cls) {
  int n = nonstatic_data_members_of(cls, access_context::unchecked()).size();
  return add_members(^^{ static constexpr int member_count() { return \(std::meta::reflect_constant(n)); } });
}

@fixed struct Point { };
@with_count struct Pair {
  int first;
  double second;
  void kept() {}
};

// Name is an ordinary class: not an alias, not a specialization of anything.
static_assert(std::is_class_v<Point> and std::is_aggregate_v<Point>);
static_assert(is_class_type(^^Point) and not is_type_alias(^^Point));
static_assert(identifier_of(^^Point) == "Point");
static_assert(sizeof(Point) == 2 * sizeof(int) and Point::dims == 2);
constexpr Point p{3, 4};
static_assert(p.sum() == 7);

static_assert(std::is_same_v<decltype(Pair::first), int>);
static_assert(std::is_same_v<decltype(Pair::second), double>);
static_assert(Pair::member_count() == 2);
template <class T> concept has_kept = requires (T t) { t.kept(); };
static_assert(has_kept<Pair>);

// The class-key is the written one: added members after the last
// access-specifier of a class are private.
consteval decorator_result counter(info) {
  return add_members(^^{
      int n = 0;
    public:
      void bump() { ++n; }
      int value() const { return n; }
  });
}
@counter class Counter { };
static_assert(not std::is_aggregate_v<Counter>);

// Members and a declaration after the class.
consteval decorator_result with_factory(info cls) {
  return add_members(^^{ int v = 7; })
	   .with_next(define_outside(^^{
	     constexpr \(cls) \(id("make_", identifier_of(cls)))() { return {}; }
	   }));
}
@with_factory struct Widget { };
static_assert(make_Widget().v == 7);

// Usable like any class afterwards.
struct Derived : Point { int z = 3; };
Point global_point;
Point make() { return {5, 6}; }
struct Point;                           // redeclaration of the same class: fine

int main() {
  Counter c;
  c.bump();
  c.bump();
  if (c.value() != 2) __builtin_abort();
  if (make().sum() != 11 or global_point.sum() != 3 or Derived{}.z != 3) __builtin_abort();
}
