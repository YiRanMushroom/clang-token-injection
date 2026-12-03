//===----------------------------------------------------------------------===//
//
// Copyright 2024 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
//
// Expression splices (R2A). Adapted from bloomberg/clang-p2996@562409c79426
// (clang/test/Reflection/splice-exprs.cpp): the parts with splices in
// nested-name-specifiers ([:^^S:]::m, R2B), using-declaration proxies and the
// member access through a private base are left out. A member of an
// anonymous union at namespace or block scope cannot be spliced, as in GCC
// (tests anon1, anon2); the fork accepts it at namespace scope.

using info = decltype(^^int);

namespace anon_union_member_splice {
struct C {
  union {
    int i;
  };
};

auto c = C{.i = 2};
auto v = c.[:^^C::i:];

static union { int m; };
constexpr auto r = ^^m;
int read() { return [:r:]; } // expected-error {{cannot splice member 'm' of an anonymous union that is not a member of a named class}}
int *addr() { return &[:r:]; } // expected-error {{cannot splice member 'm' of an anonymous union}}
void local() {
  union { int what; };
  (void)&[:^^what:]; // expected-error {{cannot splice member 'what' of an anonymous union}}
  (void)[:^^what:]; // expected-error {{cannot splice member 'what' of an anonymous union}}
}
} // namespace anon_union_member_splice

namespace idempotency {
int x;
void fn();
struct S {
  int x;
  static constexpr int s_x = 11;
  void fn();
  static void s_fn();
};
enum Enum { A, B, C };
enum class EnumCls { A, B, C };

static_assert(&[:^^x:] == &x);
static_assert([:^^fn:] == fn);

static_assert(&[:^^S::x:] == &S::x);
static_assert(&[:^^S::s_x:] == &S::s_x);
static_assert(&[:^^S::fn:] == &S::fn);
static_assert([:^^S::s_fn:] == S::s_fn);

static_assert([:^^Enum::B:] == Enum::B);
static_assert([:^^EnumCls::B:] == EnumCls::B);

// An unparenthesized splice of a variable is an lvalue of its declared type.
static_assert(__is_same(decltype([:^^x:]), int));
static_assert(__is_same(decltype(([:^^x:])), int &));
} // namespace idempotency

namespace with_variables {
consteval int fn() {
  int x = 32;

  constexpr auto rx = ^^x;
  ++[:rx:];

  return x;
}
static_assert(fn() == 33);
} // namespace with_variables

namespace with_functions {
consteval int vanilla_fn() { return 42; }
consteval int with_default_arg(int a = 5) { return a; }

constexpr info r_vanilla_fn = ^^vanilla_fn;
constexpr info r_with_default_arg = ^^with_default_arg;
static_assert([:r_vanilla_fn:]() == 42);
static_assert([:r_with_default_arg:]() == 5);
static_assert([:r_with_default_arg:](11) == 11);

// With a dependent reflection.
template <info R> consteval int fn() { return [:R:](); }
static_assert(fn<r_vanilla_fn>() == 42);
static_assert(fn<r_with_default_arg>() == 5);

void runtime() { (void)[:^^runtime:]; }
} // namespace with_functions

namespace with_shadowed_function_names {
struct B { consteval char fn() const { return 'B'; } };
struct D : B { consteval char fn() const { return 'D'; } };

constexpr auto rBfn = ^^B::fn;
constexpr auto rDfn = ^^D::fn;

constexpr D d;
constexpr auto rd = ^^d;

static_assert([:rd:].[:rBfn:]() == 'B');
static_assert([:rd:].[:rDfn:]() == 'D');
} // namespace with_shadowed_function_names

namespace with_member_access {
struct S {
  int j;
  int k;

  consteval int getJ() const { return j; }

  template <int N> consteval int getJPlusN() const { return j + N; }

  static consteval int eleven() { return 11; }

  template <int N> static consteval int constant() { return N; }
};

// Splicing dependent member references.
template <info RMem> consteval int fn() {
  S s = {11, 13};
  return s.[:RMem:] + (&s)->[:RMem:];
}
static_assert(fn<^^S::j>() == 22);
static_assert(fn<^^S::k>() == 26);

// Splicing dependent member references with pointers to members.
template <info RMem> consteval int fn2() {
  S s = {11, 13};
  return s.*(&[:RMem:]) + (&s)->*(&[:RMem:]);
}
static_assert(fn2<^^S::j>() == 22);
static_assert(fn2<^^S::k>() == 26);

// Splicing member functions.
constexpr info r_getJ = ^^S::getJ;
static_assert(S{2, 4}.[:r_getJ:]() == 2);

// Splicing static member functions.
constexpr auto rEleven = ^^S::eleven;
static_assert([:rEleven:]() == 11);

// Splicing a static member function template specialization.
constexpr auto rConst14 = ^^S::constant<14>;
static_assert([:rConst14:]() == 14);

// Splicing member function template specializations.
constexpr auto rgetJPlus5 = ^^S::getJPlusN<5>;
static_assert(S{2, 4}.[:rgetJPlus5:]() == 7);

// ... with spliced objects.
constexpr S instance{1, 4};
constexpr info rInstance = ^^instance;
static_assert([:rInstance:].[:rgetJPlus5:]() == 6);
static_assert((&[:rInstance:])->[:rgetJPlus5:]() == 6);

// Splicing a dependent object in a member access expression.
template <info RObj> consteval int fn3() { return [:RObj:].k; }
static_assert(fn3<^^instance>() == 4);

// Passing the address of a spliced operand as an argument.
consteval int getMem(const S *s, int S::*mem) { return s->*mem; }
constexpr info rJ = ^^S::j;
static_assert(getMem(&instance, &[:rJ:]) == 1);

// Member templates through 'template'.
static_assert(S{2, 4}.template [:^^S::getJPlusN:]<3>() == 5);
static_assert(template [:^^S::constant:]<9>() == 9);
template <info R, int N> consteval int callTemplate(S s) {
  return s.template [:R:]<N>();
}
static_assert(callTemplate<^^S::getJPlusN, 10>(S{1, 2}) == 11);
} // namespace with_member_access

namespace with_implicit_member_access {
struct S {
  static constexpr int l = 3;
  int k;
  void fn2() {}
  void fn() {
    static_assert([:^^l:] == 3);
    (void)this->[:^^k:];
    this->[:^^S::fn2:]();
  }
};
} // namespace with_implicit_member_access

namespace with_overridden_memfns {
struct B { consteval virtual int fn() const { return 1; } };
struct D : B { consteval int fn() const override { return 2; } };

constexpr D d;
static_assert(d.[:^^D::fn:]() == 2);
static_assert(d.[:^^B::fn:]() == 2);

// Splicing a member as an intermediate component of a member access.
struct T { struct Inner { int v; } inner; };
constexpr auto r_inner = ^^T::inner;
constexpr T t = {{4}};
static_assert(t.[:r_inner:].v == 4);
} // namespace with_overridden_memfns

namespace with_enums {
enum Enum { A, B, C };
enum class EnumCls { A, B, C };

constexpr info rB = ^^B, rClsB = ^^EnumCls::B;
static_assert(rB != rClsB);
static_assert(int([:rB:]) == int([:rClsB:]));
static_assert(static_cast<Enum>([:rClsB:]) == B);
} // namespace with_enums

namespace address_of_bit_field {
struct S {
  int x : 4, y : 4;
};

constexpr auto f() {
  constexpr auto r = ^^S::y;
  return &[:r:]; // expected-error {{address of bit-field requested}}
}
} // namespace address_of_bit_field

// Successions of ':'-characters.
namespace colon_parsing {
constexpr int x = 4;
constexpr auto rx = ^^x;
static_assert([:rx:] == 4);

constexpr unsigned Idx = 1;
constexpr int arr[] = {1, 2, 3};
static_assert(arr[::colon_parsing::Idx] == 2);

constexpr info rIdx = ^^Idx;
static_assert([:::colon_parsing::rIdx:] == 1);
static_assert(arr[[:rIdx:]] == 2);

struct WithIndexOperator {
  bool operator[:>(int); // ':>' is the digraph of ']'.
};
} // namespace colon_parsing

namespace bb_clang_p2996_issue_22_regression_test {
template <decltype(^^::) FN> struct Cls {
  template <typename RESULT, typename... Args> struct Impl {
    Impl(decltype(&[:FN:]));
  };
  template <typename RESULT, typename... Args>
  Impl(RESULT (*)(Args...)) -> Impl<RESULT, Args...>;
};

void fn(int);
static_assert(^^decltype(Cls<^^fn>::Impl(&fn)) == ^^Cls<^^fn>::Impl<void, int>);
} // namespace bb_clang_p2996_issue_22_regression_test

namespace bb_clang_p2996_issue_131_regression_test {
struct Y {
  int g(this Y const &, int, int);
};
static_assert(&Y::g == &[:^^Y::g:]);
} // namespace bb_clang_p2996_issue_131_regression_test

namespace bb_clang_p2996_issue_350_regression_test {
struct S {
  int k;
  consteval int get() const { return k; }
};

constexpr S s{3};
constexpr const S *ps = &s;
constexpr S arr[] = {{4}};

// The base of '->' is an lvalue of pointer type.
static_assert(ps->[:^^S::k:] == 3);
static_assert(ps->[:^^S::get:]() == 3);

// The base of '->' is an array, which decays to a pointer.
static_assert(arr->[:^^S::k:] == 4);

// Dependent splice with a non-dependent lvalue pointer base.
template <info M> consteval int splice_member(const S *p) { return p->[:M:]; }
static_assert(splice_member<^^S::k>(&s) == 3);
} // namespace bb_clang_p2996_issue_350_regression_test

// The P2996 example "selecting members" (part 1), adapted from clang-p2996
// p2996-ex-selecting-members-pt1.cpp.
namespace selecting_members_pt1 {
struct S { unsigned i : 2, j : 6; };
consteval auto member_number(int n) {
  if (n == 0)
    return ^^S::i;
  return ^^S::j;
}
consteval unsigned test() {
  S s{0, 0};
  s.[:member_number(1):] = 42; // Same as: s.j = 42;
  return s.j;
}
static_assert(test() == 42);
} // namespace selecting_members_pt1

// Packs of reflections.
namespace packs {
constexpr int a = 1, b = 2, c = 3;
template <info... Rs> constexpr int sum() { return (0 + ... + [:Rs:]); }
static_assert(sum<^^a, ^^b, ^^c>() == 6);
} // namespace packs
