// Converted from gcc/testsuite/g++.dg/decorators/exit-interface.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// P0707's interface as @interface: the class is replaced
// (std::meta::replace) by one where every member function is a public pure
// virtual function, with a virtual destructor; the written member functions
// are only input for the decorator.

#include <meta>
#include <gtl/tokens>
#include <type_traits>

consteval std::meta::decorator_result interface(std::meta::info proto) {
  auto ctx = std::meta::access_context::unchecked();
  if (not nonstatic_data_members_of(proto, ctx).empty())
    throw "interfaces may not contain data";

  std::meta::token_sequence body = ^^{ public: };
  for (auto mem : members_of(proto, ctx)) {
    if (not is_function(mem) or is_special_member_function(mem) or not has_identifier(mem))
      continue;
    auto params = gtl::list_builder(^^{ , });
    int k = 0;
    for (auto p : parameters_of(mem))
      params += ^^{ \(type_of(p)) \(std::meta::id("p", k++)) };
    auto quals = is_const(mem) ? ^^{ const } : ^^{ };
    body += ^^{
      virtual auto \(std::meta::id(identifier_of(mem)))(\(params)) \(quals)
          -> \(return_type_of(mem)) = 0;
    };
  }
  // The class's own name is written as a name: identifier_of(proto) is `Shape`.
  body += ^^{ virtual ~\(std::meta::id(identifier_of(proto)))() = default; };
  auto name = std::meta::id(identifier_of(proto));
  return std::meta::replace(^^{ class \(name) { \(body) }; });
}

@interface class Shape {
  int area() const;
  void scale_by(double factor);
};

static_assert(std::is_abstract_v<Shape>);
static_assert(std::is_polymorphic_v<Shape>);
static_assert(std::has_virtual_destructor_v<Shape>);
static_assert(std::is_same_v<decltype(&Shape::area), int (Shape::*)() const>);
static_assert(std::is_same_v<decltype(&Shape::scale_by), void (Shape::*)(double)>);
static_assert(is_pure_virtual(^^Shape::area) and is_pure_virtual(^^Shape::scale_by));
static_assert(is_public(^^Shape::area));
static_assert(identifier_of(^^Shape) == "Shape" and not is_type_alias(^^Shape));

int destroyed = 0;

struct Square : Shape {
  int side;
  explicit Square(int s) : side(s) {}
  int area() const override { return side * side; }
  void scale_by(double factor) override { side = static_cast<int>(side * factor); }
  ~Square() override { ++destroyed; }
};

int main() {
  Shape* s = new Square(3);
  if (s->area() != 9) __builtin_abort();
  s->scale_by(2.0);
  if (s->area() != 36) __builtin_abort();
  delete s;                             // through the generated virtual destructor
  if (destroyed != 1) __builtin_abort();
}
