// Converted from gcc/testsuite/g++.dg/decorators/inst-replace-incomplete.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Replace at instantiation: a specialization used only as an incomplete
// type before (pointer member, function parameter) is replaced when it is
// completed; an explicit instantiation of a replaced specialization; a
// decorator after the template-head that replaces.

#include <meta>

using namespace std::meta;

consteval decorator_result rep(info spec) {
  if (template_arguments_of(spec)[0] == ^^int)
    return replace(^^{ struct Box { int got = 11; int get () const { return got; } }; });
  return keep();
}
consteval decorator_result hooked(info) { return on_instantiation(^^rep); }

@hooked template <class T> struct Box { T v; int get () const { return 1; } };

struct Holder { Box<int>* p; };
int take (Box<int>* b);
Box<int>& ref ();

int take (Box<int>* b) { return b->get (); }

// Explicitly instantiated: the members of the replacement are defined.
template struct Box<long>;
template struct Box<int>;

// After the template-head: runs on each specialization, may replace it.
consteval decorator_result per_spec(info spec) {
  if (template_arguments_of(spec)[0] == ^^char)
    return replace(^^{ struct P { int c = sizeof (T) + 1; }; });
  return keep();
}
template <class T> @per_spec struct P { T v; };

static_assert(sizeof (P<char>) == sizeof (int) && sizeof (P<short>) == sizeof (short));

int main () {
  Box<int> b;
  Holder h { &b };
  if (take (h.p) != 11 || Box<long>{}.get () != 1)
    __builtin_abort ();
  if (P<char>{}.c != 2)
    __builtin_abort ();
}
