// Converted from gcc/testsuite/g++.dg/modules/tokseq-5_b.C by dg2lit.py
// REQUIRES: token-injection-run
// RUN: rm -rf %t
// RUN: split-file --leading-lines %s %t
// RUN: %clangxx -std=c++26 -freflection -ftoken-injection -fproc-macro -fmetaclass %t/tokseq-5_b.cpp -o %t/tokseq-5_b.out
// RUN: %t/tokseq-5_b.out

//--- tokseq-5_b.cpp
//
//

import "tokseq-5_a.H";
struct S { int v; };
static_assert(sq!(1 + 2) == 9);
constexpr S s{7};
static_assert(s.getv!() == 7);
static_assert(twice!(1 + 2) == 6);
constexpr W w{5};
static_assert(w++ == 6);
static_assert(waiting(s) == 8);
@add_z struct A { int a; };
static_assert(A{}.z == 3);
@zmacro{} struct B { int b; };
static_assert(B{}.z == 3);
static_assert(HZ{}.z == 3);
struct D : HRoot {};
static_assert(D::derived_from_root == 1);
// gone (a member function: adversarial round 1, rule 7) was discarded
// after completion: its name is unbound.
static_assert(sizeof(HMod) == sizeof(int));
// (An importer still finds the name gone: KNOWN_ISSUES 452.)
static_assert(std::meta::annotations_of(^^HMod).size() == 1);
static_assert(HT<int>{}.z == 3);
int main() { return sq!(2) - 4; }
