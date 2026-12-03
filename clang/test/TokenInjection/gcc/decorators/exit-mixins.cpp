// Converted from gcc/testsuite/g++.dg/decorators/exit-mixins.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections %s -o %t
// RUN: %t
// X2 decorators exit — @with_mixins<A, B>, a variable template of a callable object: the members of A and B, copied as tokens (X1), are added to the open class

#include <meta>
#include <type_traits>

template <class... Mixins>
struct with_mixins_fn {
  consteval std::meta::decorator_result operator()(std::meta::info) const {
    std::meta::token_sequence body = ^^{ };
    ((body += member_specification_tokens_of(class_definition_of(^^Mixins))), ...);
    return std::meta::add_members(body);
  }
};
template <class... Mixins>
constexpr with_mixins_fn<Mixins...> with_mixins{};

struct Counted {
  int count = 0;
  void bump() { ++count; }
};
struct Named {
  const char* name = "none";
  const char* who() const { return name; }
};

@with_mixins<Counted, Named> struct Widget {
  int id = 7;
  int twice() const { return 2 * id; }
};

static_assert(not std::is_base_of_v<Counted, Widget>);
static_assert(std::is_same_v<decltype(Widget::count), int>);
static_assert(std::is_same_v<decltype(Widget::name), const char*>);
static_assert(nonstatic_data_members_of(^^Widget, std::meta::access_context::unchecked()).size() == 3);

// No mixins: the members as written only.
@with_mixins<> struct Plain { int v = 1; };
static_assert(sizeof(Plain) == sizeof(int));

int main() {
  Widget w;
  w.bump();
  w.bump();
  if (w.count != 2 or w.twice() != 14) __builtin_abort();
  w.name = "widget";
  if (w.who()[0] != 'w') __builtin_abort();
  if (Plain{}.v != 1) __builtin_abort();
}
