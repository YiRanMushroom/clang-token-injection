// Converted from gcc/testsuite/g++.dg/decorators/member-template-handler.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t | FileCheck %s
// A decorator before the template-head of a member template of a plain class
// runs once, on the member template; here it records the template on its
// class with annotate (parent_of), and the recorded reflection is spliced.
// clang: spec 12.1, 12.4 (FIX-DECORATOR-MEMBER-TEMPLATE-BEFORE-HEAD, replacing
// the main ruling of 2026-12-08): in a class template, a decorator before the
// template-head of a member function template runs on the member template of
// each specialization when that is instantiated (M<int>::handler, once), not
// on each specialization of the member template; it counts itself at program
// start.

#include <meta>
#include <cstdio>

using namespace std::meta;

struct entry {
  info handler;
  int id;
};

// On the final member template (a decorator of a member of a plain class
// runs on a prototype in a reserved class).
template <int Id> consteval void record_fin(info tmpl) {
  annotate(parent_of(tmpl), reflect_constant(entry{ .handler = tmpl, .id = Id }));
}
struct record {
  int id;
  consteval decorator_result operator()(info) const {
    return on_finalize(substitute(^^record_fin, { reflect_constant(id) }));
  }
};

consteval entry entry_of(info cls) {
  return extract<entry>(annotations_of_with_type(cls, ^^entry)[0]);
}

struct target_a { static constexpr int value = 10; };
struct target_b { static constexpr int value = 20; };

int runs = 0;
consteval decorator_result count(info spec) {
  at_runtime(^^{ ++runs; });
  return keep();
}

template <class T>
class M {
public:
  T base;
  @count template <info target> int handler() const {
    return base + [: target :]::value;
  }
};

class Plain {
public:
  int base = 3;
  @record{ 2 } template <info target> int handler() const {
    return base + [: target :]::value;
  }
};

constexpr entry e_plain = entry_of(^^Plain);
static_assert(is_template(e_plain.handler) && e_plain.id == 2);

int main() {
  M<int> m{ 5 };
  int a = m.template handler<^^target_a>();
  constexpr info spec = substitute(^^M<int>::handler, { reflect_constant(^^target_b) });
  int b = m.[: spec :]() + 0 * m.template handler<^^target_a>();
  Plain p;
  int c = p.template [: e_plain.handler :]<^^target_b>();
  std::printf("%d %d %d %d\n", a, b, c, runs);
  if (a != 15 || b != 25 || c != 23 || runs != 1)
    __builtin_abort();
}
// dg2lit: dg-output, see the CHECK lines at the end

// dg-output of the original test:
// CHECK: 15 25 23 1
