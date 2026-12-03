// Converted from gcc/testsuite/g++.dg/decorators/operator-templates-needs-remove.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// REQUIRES: token-injection-open-entity
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// (needs std::meta::remove and define_outside: the decorator changes the
// signature of the selected specialization) Decorated operator function
// templates: the transformed form does not accept the operands, it is
// discarded and the resolution is redone among the other candidates.  The
// rest of the original test is operator-templates.C (set_body).

#include <meta>

using seq = std::meta::token_sequence;

struct VB { int v; };
struct V : VB {};
consteval seq reject(std::meta::info f) {
  return ^^{ constexpr int operator-(\(type_of(parameters_of(f)[0])) a, int) { return 0; } };
}
template <class T> @reject constexpr int operator-(T a, T b) { return a.v - b.v; }
constexpr int operator-(VB a, VB b) { return a.v - b.v + 100; }
static_assert(V{{5}} - V{{2}} == 103);

int main() { }
