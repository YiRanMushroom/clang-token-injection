// Converted from gcc/testsuite/g++.dg/decorators/member-template-handler.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t | FileCheck %s
// A void decorator before the template-head of a member template of a class template runs once per instantiation of the class, on the member template of that specialization (M<int>::handler, a template); here it records the template on its class with annotate (parent_of), and the recorded reflection is spliced and substituted; the same on a plain class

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

template <class T>
class M {
public:
  T base;
  @record{ 1 } template <info target> int handler() const {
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

constexpr entry e_int = entry_of(^^M<int>);
static_assert(is_template(e_int.handler) && e_int.id == 1);
static_assert(parent_of(e_int.handler) == ^^M<int>);
static_assert(entry_of(^^M<long>).handler != e_int.handler);   // per instantiation
constexpr entry e_plain = entry_of(^^Plain);
static_assert(is_template(e_plain.handler) && e_plain.id == 2);

int main() {
  M<int> m{ 5 };
  int a = m.template [: e_int.handler :]<^^target_a>();
  constexpr info spec = substitute(e_int.handler, { reflect_constant(^^target_b) });
  int b = m.[: spec :]();
  Plain p;
  int c = p.template [: e_plain.handler :]<^^target_b>();
  std::printf("%d %d %d\n", a, b, c);
  if (a != 15 || b != 25 || c != 23)
    __builtin_abort();
}
// dg2lit: dg-output, see the CHECK lines at the end

// dg-output of the original test:
// CHECK: 15 25 23
