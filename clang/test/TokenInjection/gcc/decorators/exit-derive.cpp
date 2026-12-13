// Converted from gcc/testsuite/g++.dg/decorators/exit-derive.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// X2 decorators exit — a derive-like @with_eq: the class stays as written and an operator== over its data members is defined after it, in the enclosing namespace (define_outside)

#include <meta>
#include <gtl/tokens>

consteval std::meta::decorator_result with_eq(std::meta::info cls) {
  auto cmp = gtl::list_builder(^^{ and });
  for (auto m : nonstatic_data_members_of(cls, std::meta::access_context::unchecked())) {
    auto mn = std::meta::id(identifier_of(m));
    cmp += ^^{ a.\(mn) == b.\(mn) };
  }
  return std::meta::define_outside(^^{
    constexpr bool operator==(const \(cls)& a, const \(cls)& b) {
      return \(cmp);
    }
  });
}

@with_eq struct P {
  int x;
  int y;
  constexpr int sum() const { return x + y; }
};

static_assert(P{1, 2} == P{1, 2});
static_assert(P{1, 2} != P{2, 1});
static_assert(P{3, 4}.sum() == 7);

namespace geo {
  @with_eq struct Line : P { int z = 0; };
}
static_assert(geo::Line{{1, 2}, 3} == geo::Line{{1, 2}, 3});

int main() {
  P a{5, 6}, b{5, 6};
  if (not (a == b) or a.sum() != 11) __builtin_abort();
}
