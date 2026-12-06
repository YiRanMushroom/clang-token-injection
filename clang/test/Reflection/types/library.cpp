// G5-SUBST: the std::meta traits that substitute into the standard library's
// trait (is_swappable*, is_invocable*, common_type, common_reference,
// invoke_result, unwrap_reference, unwrap_ref_decay, tuple_size,
// tuple_element, variant_size, variant_alternative), against the stub library
// in Inputs/subst.

// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -std=c++26 -freflection -fsyntax-only -verify -I %S/Inputs/subst -I %S/Inputs %s -fexperimental-new-constant-interpreter

#include <meta>
#include <tuple>
#include <variant>

using namespace std::meta;

struct Swappable {};
struct ThrowingSwap {
  ThrowingSwap(ThrowingSwap &&) noexcept(false);
  ThrowingSwap &operator=(ThrowingSwap &&) noexcept(false);
};
struct NoAssign {
  NoAssign &operator=(NoAssign &&) = delete;
};
struct A {};
struct B {};
void swap(A &, B &) noexcept;
void swap(B &, A &) noexcept;

static_assert(is_swappable_type(^^int));
static_assert(is_swappable_type(^^Swappable));
static_assert(!is_swappable_type(^^NoAssign));
static_assert(is_nothrow_swappable_type(^^int));
static_assert(is_swappable_type(^^ThrowingSwap));
static_assert(!is_nothrow_swappable_type(^^ThrowingSwap));
static_assert(!is_nothrow_swappable_type(^^NoAssign));
static_assert(is_swappable_with_type(^^A &, ^^B &));
static_assert(is_nothrow_swappable_with_type(^^A &, ^^B &));
static_assert(!is_swappable_with_type(^^A &, ^^int &));
static_assert(!is_nothrow_swappable_with_type(^^A &, ^^int &));
using IntRef = int &;
static_assert(is_swappable_with_type(^^IntRef, ^^IntRef));

struct F {
  long operator()(int) const noexcept;
  void operator()(int, int) const;
};
using Fn = int(double);

static_assert(is_invocable_type(^^F, {^^int}));
static_assert(is_invocable_type(^^F, {^^int, ^^int}));
static_assert(!is_invocable_type(^^F, {}));
static_assert(!is_invocable_type(^^F, {^^F}));
static_assert(is_invocable_type(^^Fn *, {^^float}));
static_assert(is_nothrow_invocable_type(^^F, {^^int}));
static_assert(!is_nothrow_invocable_type(^^F, {^^int, ^^int}));
static_assert(is_invocable_r_type(^^long long, ^^F, {^^int}));
static_assert(!is_invocable_r_type(^^F, ^^F, {^^int}));
static_assert(is_invocable_r_type(^^void, ^^F, {^^int, ^^int}));
static_assert(is_nothrow_invocable_r_type(^^long, ^^F, {^^int}));
static_assert(!is_nothrow_invocable_r_type(^^void, ^^F, {^^int, ^^int}));
static_assert(invoke_result(^^F, {^^int}) == ^^long);
static_assert(invoke_result(^^F, {^^int, ^^int}) == ^^void);
static_assert(invoke_result(^^Fn *, {^^int}) == ^^int);

// A range other than an initializer_list.
struct Args {
  info a[2] = {^^int, ^^int};
  constexpr const info *begin() const { return a; }
  constexpr const info *end() const { return a + 2; }
};
static_assert(invoke_result(^^F, Args{}) == ^^void);
static_assert(common_type(Args{}) == ^^int);

static_assert(common_type({^^int}) == ^^int);
static_assert(common_type({^^const int &}) == ^^int);
static_assert(common_type({^^int, ^^long}) == ^^long);
static_assert(common_type({^^char, ^^short, ^^double}) == ^^double);
static_assert(common_type({^^int &, ^^int &}) == ^^int);
static_assert(common_reference({^^int &, ^^int &}) == ^^int &);
static_assert(common_reference({^^int, ^^long}) == ^^long);
// The result is the type, not the alias the trait names.
using Long = long;
static_assert(common_type({^^Long}) == ^^long);
static_assert(common_type({^^Long}) != ^^Long);

consteval bool common_type_of(info t, info u) {
  return common_type({t, u}) == ^^int; // expected-note {{in call to}}
}
// expected-note@* {{the template arguments do not form a valid template-id for 'common_type_t'}}
// expected-note@* {{in call to '__substitute_after}}
static_assert(common_type_of(^^int, ^^A)); // expected-error {{not an integral constant expression}} \
                                            // expected-note {{in call to}}

static_assert(unwrap_reference(^^int) == ^^int);
static_assert(unwrap_reference(^^std::reference_wrapper<A>) == ^^A &);
static_assert(unwrap_reference(^^const std::reference_wrapper<A>) ==
              ^^const std::reference_wrapper<A>);
static_assert(unwrap_ref_decay(^^const std::reference_wrapper<A> &) == ^^A &);
static_assert(unwrap_ref_decay(^^int[3]) == ^^int *);

using T3 = std::tuple<int, char &, A>;
static_assert(tuple_size(^^T3) == 3);
static_assert(tuple_size(^^const T3) == 3);
static_assert(tuple_size(^^std::tuple<>) == 0);
static_assert(tuple_element(0, ^^T3) == ^^int);
static_assert(tuple_element(1, ^^T3) == ^^char &);
static_assert(tuple_element(2, ^^const T3) == ^^const A);

// A tuple-like class of the program.
struct Point { int x, y; };
template <> struct std::tuple_size<Point> {
  static constexpr std::size_t value = 2;
};
template <std::size_t I> struct std::tuple_element<I, Point> { using type = int; };
static_assert(tuple_size(^^Point) == 2);
static_assert(tuple_element(1, ^^Point) == ^^int);

using V = std::variant<int, A, double>;
static_assert(variant_size(^^V) == 3);
static_assert(variant_size(^^const V) == 3);
static_assert(variant_alternative(1, ^^V) == ^^A);
static_assert(variant_alternative(2, ^^const V) == ^^const double);

consteval bool alternative_of_int() {
  return variant_alternative(0, ^^int) == ^^int; // expected-note {{in call to}}
}
// expected-note@* {{the template arguments do not form a valid template-id for 'variant_alternative_t'}}
// expected-note@* {{in call to '__substitute<2UL>}}
static_assert(alternative_of_int()); // expected-error {{not an integral constant expression}} \
                                // expected-note {{in call to}}
