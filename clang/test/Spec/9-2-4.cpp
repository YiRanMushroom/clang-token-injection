// recon/spec/behavior.md 9.2, example 4: in the tokens of define_outside the class of an
// out-of-class definition may be given by its reflection.

// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -Xclang -verify %s -o %t
// RUN: %t

// expected-no-diagnostics
#include <meta>
using namespace std::meta;

consteval decorator_result outf(info c) { return define_outside(^^{ int \(c)::f() { return 5; } }); }
@outf struct D { int f(); };         // with c = ^^D:  int D::f() { return 5; }

static_assert(has_definition(^^D::f));
static_assert(type_of(^^D::f) == ^^int());

int main() { return D{}.f() == 5 ? 0 : 1; }
