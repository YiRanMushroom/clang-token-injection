// Adding a base to a class that is being defined, after members exist.
// setBases() alone only accumulates flags and misses facts that depend on
// member order, so the definition data is recomputed.
//
// Adapted from the phase-0 spike S3 of this project (spike/class-mutation,
// 8134ee660a7e, clang/test/SemaCXX/debug-class-mutation-add-base.cpp), where a
// test-only pragma drove the mechanism; here __builtin_ti_test_generic3
// does (clang/lib/Sema/SemaClassMutation.cpp).

// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// expected-no-diagnostics

#define REMOVE(name) static_assert(__builtin_ti_test_generic3(0, name))
#define ADD_BASE(B) static_assert(__builtin_ti_test_generic3(1, (B *)0))
#define ADD_VBASE(B) static_assert(__builtin_ti_test_generic3(2, (B *)0))

// 1. A polymorphic base: polymorphic, not an aggregate, and a member declared
//    before the base existed overrides the base's virtual function.
struct VB { constexpr virtual int v() const { return 1; } };
struct A1 {
  constexpr int v() const { return 2; }
  ADD_BASE(VB);
};
static_assert(__is_polymorphic(A1));
static_assert(!__is_aggregate(A1));
static_assert(__is_base_of(VB, A1));
constexpr int call(const VB &b) { return b.v(); }
static_assert(call(A1{}) == 2);

// 2. A base with fields after a field of the class itself: not standard
//    layout (the field's own check ran before the base existed).
struct F { int f; };
struct A2 {
  int a;
  ADD_BASE(F);
};
static_assert(!__is_standard_layout(A2));
static_assert(sizeof(A2) == 2 * sizeof(int));
static_assert(__is_aggregate(A2));
constexpr A2 a2{{1}, 2};
static_assert(a2.f == 1 && a2.a == 2);

// 3. An empty base keeps standard layout and size.
struct E {};
struct A3 {
  int a;
  ADD_BASE(E);
};
static_assert(__is_standard_layout(A3));
static_assert(sizeof(A3) == sizeof(int));
static_assert(__is_empty(E) && !__is_empty(A3));

// 4. A virtual base: not trivially copyable, not an aggregate.
struct V {};
struct A4 {
  int a;
  ADD_VBASE(V);
};
static_assert(!__is_trivially_copyable(A4));
static_assert(!__is_aggregate(A4));
static_assert(__is_base_of(V, A4));
static_assert(sizeof(A4) > sizeof(int));

// 5. A base whose copy constructor is deleted: the implicit copy constructor
//    of the class is deleted, the default constructor is not.
struct NoCopy {
  NoCopy() = default;
  NoCopy(const NoCopy &) = delete;
};
struct A5 {
  int a;
  ADD_BASE(NoCopy);
};
static_assert(!__is_constructible(A5, const A5 &));
static_assert(__is_constructible(A5));

// 6. A base whose copy constructor takes a non-const reference: the implicit
//    copy constructor of the class becomes A6(A6 &).
struct MutCopy {
  MutCopy() = default;
  MutCopy(MutCopy &);
};
struct A6 {
  int a;
  ADD_BASE(MutCopy);
};
static_assert(!__is_constructible(A6, const A6 &));
static_assert(__is_constructible(A6, A6 &));

// 7. A base with a non-trivial destructor, added after a member removal.
struct D { ~D(); };
struct A7 {
  int a;
  int gone;
  REMOVE("gone");
  ADD_BASE(D);
};
static_assert(!__is_trivially_destructible(A7));
static_assert(sizeof(A7) == sizeof(int));
