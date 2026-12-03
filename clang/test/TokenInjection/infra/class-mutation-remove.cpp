// Removing a member from the class being defined:
// CXXRecordDecl::recomputeDefinitionData() must undo everything the member
// contributed. Checked through observable behaviour.
//
// Adapted from the phase-0 spike S3 of this project (spike/class-mutation,
// 8134ee660a7e, clang/test/SemaCXX/debug-class-mutation-remove.cpp), where a
// test-only pragma drove the mechanism; here __builtin_ti_test_generic3
// does (clang/lib/Sema/SemaClassMutation.cpp).

// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// expected-no-diagnostics

#define REMOVE(name) static_assert(__builtin_ti_test_generic3(0, name))
#define ADD_BASE(B) static_assert(__builtin_ti_test_generic3(1, (B *)0))
#define ADD_VBASE(B) static_assert(__builtin_ti_test_generic3(2, (B *)0))

// 1. Removing the only virtual function: not polymorphic, aggregate again.
struct R1 {
  int x;
  virtual void f();
  REMOVE("f");
};
static_assert(!__is_polymorphic(R1));
static_assert(__is_aggregate(R1));
static_assert(__is_trivially_copyable(R1));
static_assert(__is_standard_layout(R1));
static_assert(sizeof(R1) == sizeof(int));

// 2. Removing the user-declared copy constructor and destructor.
struct R2 {
  int x;
  R2(const R2 &);
  ~R2();
  REMOVE("R2");
  REMOVE("~R2");
};
static_assert(__is_trivially_copyable(R2));
static_assert(__is_trivially_destructible(R2));
static_assert(__is_aggregate(R2));
constexpr R2 r2{1};
static_assert(R2(r2).x == 1);

// 3. Removing a data member: layout, member access, aggregate init.
struct R3 {
  int a;
  double removed;
  int b;
  REMOVE("removed");
};
static_assert(sizeof(R3) == 2 * sizeof(int));
static_assert(__builtin_offsetof(R3, b) == sizeof(int));
template <class T> concept HasRemoved = requires(T t) { t.removed; };
static_assert(!HasRemoved<R3>);
constexpr R3 r3{1, 2};
static_assert(r3.a == 1 && r3.b == 2);

// 4. Cached tokens of removed members are never parsed: an in-class body,
//    a default argument and a default member initializer.
struct R4 {
  int f() { return undeclared_in_removed_body; }
  void k(int = undeclared_in_removed_default_argument);
  int g = undeclared_in_removed_initializer;
  int h = 3;
  REMOVE("f");
  REMOVE("k");
  REMOVE("g");
};
static_assert(sizeof(R4) == sizeof(int));
static_assert(R4{}.h == 3);

// 5. Union: a member with a non-trivial copy constructor makes the implicit
//    copy constructor deleted; removing it restores a trivial one.
struct NT { NT(const NT &); };
union R5 {
  int i;
  NT nt;
  REMOVE("nt");
};
static_assert(__is_trivially_copyable(R5));
static_assert(__is_constructible(R5, const R5 &));

// 6. Removing the only pure virtual function: no longer abstract.
struct R6 {
  virtual void f() = 0;
  virtual void g();
  REMOVE("f");
};
static_assert(!__is_abstract(R6));
static_assert(__is_polymorphic(R6));

// 7. Static data members, nested types, aliases and member templates.
struct R7 {
  static int s;
  using T = int;
  struct N {};
  template <class U> void tf(U);
  int keep;
  REMOVE("s");
  REMOVE("T");
  REMOVE("N");
  REMOVE("tf");
};
template <class C> concept HasS = requires { C::s; };
template <class C> concept HasT = requires { typename C::T; };
template <class C> concept HasN = requires { typename C::N; };
template <class C> concept HasTf = requires(C c) { c.tf(0); };
static_assert(!HasS<R7> && !HasT<R7> && !HasN<R7> && !HasTf<R7>);
static_assert(__is_aggregate(R7) && sizeof(R7) == sizeof(int));

// 8. A removed private field does not keep the class non-standard-layout
//    (mixed access) or non-aggregate.
struct R8 {
  int pub;
private:
  int priv;
public:
  REMOVE("priv");
};
static_assert(__is_standard_layout(R8));
static_assert(__is_aggregate(R8));

// 9. Removing a nested class: the members of a nested class are parsed at the
//    end of the outermost class, and those of the removed class are not.
struct R9 {
  struct N {
    int f() { return undeclared_in_removed_nested_body; }
    int m = undeclared_in_removed_nested_initializer;
  };
  REMOVE("N");
  int keep;
};
template <class C> concept HasN9 = requires { typename C::N; };
static_assert(!HasN9<R9> && sizeof(R9) == sizeof(int));
