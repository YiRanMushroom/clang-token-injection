// Converted from gcc/testsuite/g++.dg/decorators/inst-replace-member.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Replace at instantiation: a member of a class template replaced or
// discarded by its decorator, per specialization.  The replacing member
// takes the place of the old one (layout, members_of order).

#include <meta>

using namespace std::meta;

consteval decorator_result widen(info m) {
  if (template_arguments_of(parent_of(m))[0] == ^^int)
    return replace(^^{ long long \(id(identifier_of(m))); });
  return keep();
}
consteval decorator_result drop_for_char(info m) {
  if (template_arguments_of(parent_of(m))[0] == ^^char)
    return discard();
  return keep();
}
consteval decorator_result other_body(info m) {
  if (template_arguments_of(parent_of(m))[0] == ^^int)
    return replace(^^{ int f() const { return sizeof(T) * 10; } });
  return keep();
}

template <class T> struct S {
  @widen T x;
  @drop_for_char int helper() const { return 7; }
  @other_body int f() const { return 1; }
  int other() const { return 1; }
};

static_assert(__is_same(decltype(S<int>::x), long long));
static_assert(__is_same(decltype(S<short>::x), short));

template <class T> struct L { char a; @widen T x; char b; };
static_assert(__builtin_offsetof(L<int>, x) == 8 && __builtin_offsetof(L<int>, b) == 16);
constexpr auto ms = std::define_static_array(nonstatic_data_members_of(^^L<int>, access_context::unchecked()));
static_assert(ms.size() == 3 && identifier_of(ms[1]) == "x" && identifier_of(ms[2]) == "b");

template <class U> concept has_helper = requires (U u) { u.helper(); };
static_assert(has_helper<S<int>> && !has_helper<S<char>>);

int main() {
  S<int> a{};
  S<short> b{};
  S<char> c{};
  if (a.f() != 40 || b.f() != 1 || a.helper() != 7 || c.other() != 1)
    __builtin_abort ();
}
