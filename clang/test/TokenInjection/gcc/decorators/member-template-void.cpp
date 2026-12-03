// Converted from gcc/testsuite/g++.dg/decorators/member-template-void.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t | FileCheck %s
// Void decorators on members of a class template run per instantiation of the class, on the instantiated member (functions, data members, static data members), before the class's own void decorators; the decorator expression may depend on the template parameters

#include <meta>
#include <cstdio>

using namespace std::meta;

struct mark {
  int n;
  consteval decorator_result operator()(info member) const {
    annotate(member, reflect_constant(*this));
    return keep();
  }
};

consteval int mark_of(info r) {
  auto a = annotations_of_with_type(r, ^^mark);
  return a.empty() ? -1 : extract<mark>(a[0]).n;
}

// The class decorator runs after the member decorators: it sees their
// annotations.
consteval void sum_marks_fin(info cls) {
  int s = 0;
  for (info m : members_of(cls, access_context::unchecked()))
    if (!annotations_of_with_type(m, ^^mark).empty())
      s += mark_of(m);
  annotate(cls, reflect_constant(s));
}
consteval std::meta::decorator_result sum_marks(std::meta::info) { return std::meta::on_finalize(^^sum_marks_fin); }

template <class T>
@sum_marks
class M {
public:
  @mark{ 1 } T* get() const { return p; }
  @mark{ int(sizeof(T)) } static int size();
  @(mark{ 10 }) static constexpr bool flag = true;
private:
  @mark{ 100 } T* p = nullptr;
  int unmarked;
};

template <class T> int M<T>::size() { return sizeof (T); }

template <class T> struct P;
template <class T> struct P<T*> {
  @mark{ 7 } void f();
};

int main() {
  constexpr int g_int = mark_of(^^M<int>::get);
  constexpr int s_int = mark_of(^^M<int>::size);
  constexpr int s_long = mark_of(^^M<long long>::size);
  constexpr int f_int = mark_of(^^M<int>::flag);
  constexpr int cls_int
    = extract<int>(annotations_of_with_type(^^M<int>, ^^int)[0]);
  constexpr int pf = mark_of(^^P<int*>::f);
  std::printf("%d %d %d %d %d %d\n", g_int, s_int, s_long, f_int, cls_int, pf);
  if (g_int != 1 || s_int != 4 || s_long != 8 || f_int != 10
      || cls_int != 1 + 4 + 10 + 100 || pf != 7)
    __builtin_abort();
}
// dg2lit: dg-output, see the CHECK lines at the end

// dg-output of the original test:
// CHECK: 1 4 8 10 115 7
