// Errors of the test-only class mutation hook __builtin_ti_test_generic3,
// and lookup after a removal.
//
// Adapted from the phase-0 spike S3 of this project (spike/class-mutation,
// 8134ee660a7e, clang/test/SemaCXX/debug-class-mutation-errors.cpp), where a
// test-only pragma drove the mechanism; here __builtin_ti_test_generic3
// does (clang/lib/Sema/SemaClassMutation.cpp).

// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify %s

#define REMOVE(name) static_assert(__builtin_ti_test_generic3(0, name))
#define ADD_BASE(B) static_assert(__builtin_ti_test_generic3(1, (B *)0))
#define ADD_VBASE(B) static_assert(__builtin_ti_test_generic3(2, (B *)0))

static_assert(__builtin_ti_test_generic3(0, "x")); // expected-error {{must be used in the member specification of a class that is not a template}}
void in_function() {
  (void)__builtin_ti_test_generic3(0, "x"); // expected-error {{must be used in the member specification}}
}

struct E {};

struct Err1 {
  int a;
  REMOVE("nothere"); // expected-error {{no member named 'nothere'}}
  REMOVE("~nothere"); // expected-error {{no member named '~nothere'}}
  ADD_BASE(E);
  ADD_BASE(E); // expected-error {{base class 'E' specified more than once as a direct base class}}
  ADD_BASE(int); // expected-error {{the base must be given as a pointer to a class}}
  static_assert(__builtin_ti_test_generic3(3, "a")); // expected-error {{unknown mode}}
  static_assert(__builtin_ti_test_generic3(0)); // expected-error {{wrong number of arguments}}
  static_assert(__builtin_ti_test_generic3(0, 42)); // expected-error {{the member name must be a string literal}}
};
static_assert(__is_base_of(E, Err1));

template <class T> struct Err2 {
  REMOVE("x"); // expected-error {{not a template}}
  int x;
};

// Unqualified lookup in later member declarations and in default member
// initializers no longer finds a removed member.
struct Err3 {
  int removedmember;
  REMOVE("removedmember");
  int b = removedmember; // expected-error {{undeclared identifier 'removedmember'}}
  decltype(removedmember) c; // expected-error {{undeclared identifier 'removedmember'}}
};

// Qualified lookup after the class is complete.
struct Err4 {
  static constexpr int k = 1;
  REMOVE("k");
};
int use = Err4::k; // expected-error {{no member named 'k' in 'Err4'}}

// Anonymous members and using-declarations are not supported.
struct Err5 {
  union { int u; };
  REMOVE("u"); // expected-error {{cannot remove 'u'}}
};
struct Base6 { int b; };
struct Err6 : Base6 {
  using Base6::b;
  REMOVE("b"); // expected-error {{cannot remove 'b'}}
};
