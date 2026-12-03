// Converted from gcc/testsuite/g++.dg/decorators/merge6-member-forms-set-body.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Member decorators of class templates (template-member-decorators) with
// the decorator grammar (decorator-grammar): a struct decorator with a
// braced-init-list on a member function of a class template, declared in
// the class and defined outside; decorators on members of a plain class:
// one gives member functions declared without a definition a body
// (set_body, open-entity), others queue define_outside, on_finalize and
// add_members.

#include <meta>

using namespace std::meta;

struct mark {
  int n;
  consteval decorator_result operator()(info m) const {
    annotate(m, reflect_constant(*this));
    return keep();
  }
};

consteval int mark_of(info r) {
  auto a = annotations_of_with_type(r, ^^mark);
  return a.empty() ? -1 : extract<mark>(a[0]).n;
}

template <class T>
struct M {
  @mark{ 1 } T* get() const;
  @mark{ .n = 3 } static int size();
  T* p = nullptr;
};
template <class T> T* M<T>::get() const { return p; }
template <class T> int M<T>::size() { return sizeof(T); }

consteval decorator_result with_body(info p) {
  set_body(p, ^^{ { return 5; } });
  return keep();
}
struct seen { int v; };
consteval void note_seen(info e) { annotate(e, reflect_constant(seen{8})); }
consteval decorator_result out_and_then(info) {
  return define_outside(^^{ constexpr int c_out = 9; }).with_next(on_finalize(^^note_seen));
}
consteval decorator_result more(info) {
  return add_members(^^{ int extra() const { return 6; } });
}

namespace n {
  struct C {
    @with_body int f() const;
    @mark{ 2 } @with_body int g() const;
    @out_and_then int x = 0;
    @more struct Inner { };
  };
}

int main() {
  M<int> m;
  constexpr int a = mark_of(^^M<int>::get), b = mark_of(^^M<long>::size);
  n::C c;
  constexpr int g = mark_of(^^n::C::g);
  constexpr int s = extract<seen>(annotations_of_with_type(^^n::C::x, ^^seen)[0]).v;
  if (m.get() != nullptr || M<long>::size() != sizeof(long) || a != 1 || b != 3
      || c.f() != 5 || c.g() != 5 || g != 2 || n::c_out != 9 || s != 8
      || n::C::Inner{}.extra() != 6)
    __builtin_abort ();
}
