// Facts that depend on the order of bases and members, and overriding, after
// a base is added to a class whose members already exist. A plain
// incremental setBases() gets these wrong; recomputeDefinitionData() replays
// the bases first, then the members.
//
// Adapted from the phase-0 spike S3 of this project (spike/class-mutation,
// 8134ee660a7e, clang/test/SemaCXX/debug-class-mutation-order.cpp), where a
// test-only pragma drove the mechanism; here __builtin_ti_test_generic3
// does (clang/lib/Sema/SemaClassMutation.cpp).

// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify %s

#define REMOVE(name) static_assert(__builtin_ti_test_generic3(0, name))
#define ADD_BASE(B) static_assert(__builtin_ti_test_generic3(1, (B *)0))
#define ADD_VBASE(B) static_assert(__builtin_ti_test_generic3(2, (B *)0))

namespace standard_layout {
struct E {};
struct F1 { int f1; };
struct F2 { int f2; };

// The field's own check "a base has fields" ran before the base existed.
struct S1 {
  int a;
  ADD_BASE(F1);
};
static_assert(!__is_standard_layout(S1));

// The first member has the type of an (empty) base: not standard layout.
// The check in addedMember looks at bases() when the field is added.
struct S2 {
  E first;
  int x;
  ADD_BASE(E);
};
static_assert(!__is_standard_layout(S2));
// Control: the same class with the base written in the base clause.
struct S2ref : E {
  E first;
  int x;
};
static_assert(!__is_standard_layout(S2ref));

// Two bases with fields: one from the base clause, one added.
struct S3 : F1 {
  ADD_BASE(F2);
};
static_assert(!__is_standard_layout(S3));

// Members only in the added base, none in the class: still standard layout.
struct S4 {
  void f();
  ADD_BASE(F1);
};
static_assert(__is_standard_layout(S4));
static_assert(sizeof(S4) == sizeof(int));

// Removing the field that made the class non-standard-layout.
struct S5 : F1 {
  int own;
  REMOVE("own");
};
static_assert(__is_standard_layout(S5));
} // namespace standard_layout

namespace overriders {
struct B1 { constexpr virtual int v() const { return 1; } };
struct B2 { constexpr virtual int v() const { return 10; } };
constexpr int via1(const B1 &b) { return b.v(); }
constexpr int via2(const B2 &b) { return b.v(); }

// One member overrides the same-named virtual function of both added bases.
struct O1 {
  constexpr int v() const { return 2; }
  ADD_BASE(B1);
  ADD_BASE(B2);
};
static_assert(via1(O1{}) == 2 && via2(O1{}) == 2);

// A base in the base clause plus an added one: the existing override is not
// recorded twice and the new one is added.
struct O2 : B1 {
  constexpr int v() const override { return 3; }
  ADD_BASE(B2);
};
static_assert(via1(O2{}) == 3 && via2(O2{}) == 3);

// A different signature does not override.
struct O3 {
  constexpr int v(int) const { return 4; }
  ADD_BASE(B1);
};
static_assert(via1(O3{}) == 1);

// A pure virtual function of the added base is implemented by an earlier
// member: not abstract. Without the member: abstract.
struct P { virtual int p() const = 0; };
struct O4 {
  int p() const { return 5; }
  ADD_BASE(P);
};
static_assert(!__is_abstract(O4));
struct O5 {
  int unrelated;
  ADD_BASE(P);
};
static_assert(__is_abstract(O5));

// A destructor declared before a base with a virtual destructor is added
// becomes virtual.
struct VD { virtual ~VD(); };
struct O6 {
  ~O6();
  ADD_BASE(VD);
};
static_assert(__has_virtual_destructor(O6));

// Overriding a final function of the added base is diagnosed.
struct Fin { virtual void f() final; }; // expected-note {{overridden virtual function is here}}
struct O7 {
  void f(); // expected-error {{declaration of 'f' overrides a 'final' function}}
  ADD_BASE(Fin);
};
} // namespace overriders
