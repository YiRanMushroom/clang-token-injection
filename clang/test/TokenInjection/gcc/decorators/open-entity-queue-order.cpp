// Converted from gcc/testsuite/g++.dg/decorators/open-entity-queue-order.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// Decorators on the open entity: the work queue of a class (user decision).
// After the class's own decorators: the on_class_completing metafunctions
// attached to it (by its members' decorators while the body was parsed, in
// declaration order, then by its own decorators), and in the first round
// the on_derived metafunctions of its bases; what is attached during a
// round runs in the next round.  Each hook records itself by annotating
// the class with its number.

#include <meta>

using info = std::meta::info;
using namespace std::meta;

template <int N>
consteval void rec(info c) { annotate(c, reflect_constant(N)); }

template <int N>
consteval decorator_result hook(info c) {
  rec<N>(c);
  return keep();
}

// Hook 5 attaches hook 7 (next round) and adds a member whose decorator
// attaches hook 6 (also next round, before 7: attached first).
consteval decorator_result attach_six(info) {
  return on_class_completing(^^hook<6>);
}
consteval decorator_result hook5(info c) {
  rec<5>(c);
  return add_members(^^{ @attach_six int late; })
    .with_next(on_class_completing(^^hook<7>));
}

// Member decorators: hooks 2 and 3 in declaration order.
consteval decorator_result member2(info) { return on_class_completing(^^hook<2>); }
consteval decorator_result member3(info) { return on_class_completing(^^hook<3>); }

// The class's own decorators: 1 runs at once; 4 and 5 are queued after the
// members' hooks.
consteval decorator_result own(info c) {
  rec<1>(c);
  return on_class_completing(^^hook<4>).with_next(on_class_completing(^^hook5));
}

// on_derived: hook 8 attached to the base runs in the first round, after
// the hooks attached to the class itself.
consteval decorator_result base(info) { return on_derived(^^hook<8>); }
@base struct B { };

@own struct D : B {
  @member2 int x;
  @member3 int y;
};

consteval bool order(info c, std::initializer_list<int> want) {
  auto a = annotations_of(c);
  if (a.size() != want.size())
    return false;
  int i = 0;
  for (int w : want)
    if (extract<int>(constant_of(a[i++])) != w)
      return false;
  return true;
}

// Round 0: own decorator (1); queue: 2, 3, 4, 5, then on_derived 8.
// Round 1: 6 (attached by the member that 5 added), 7.
static_assert(order(^^D, {1, 2, 3, 4, 5, 8, 6, 7}));
static_assert(order(^^B, {}));
