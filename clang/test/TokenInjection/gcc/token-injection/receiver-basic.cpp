// Converted from gcc/testsuite/g++.dg/token-injection/receiver-basic.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics
// P4380R1 §3.10, project form (receiver macro) — expr.name!(...) and expr->name!(...): `receiver` is the tokens of the postfix-expression left of the dot or arrow, as written
// PROJECT DESIGN (milestones-r1.md M7).  To find where the receiver starts
// the compiler parses it once as an ordinary expression, then passes a copy
// of exactly those tokens to the macro and discards the parsed expression.
// `args` is everything between the brackets, as in M4.

#include <meta>
#include <string_view>

using seq = std::meta::token_sequence;
using namespace std::literals;

// What the macro received, as text.
consteval auto recv(seq receiver, seq) -> seq {
  return ^^{ \(std::meta::str_lit(display_string_of(receiver))) };
} consteval recv!(this auto&&, ...) = recv;
consteval auto recv_is(seq receiver, seq args) -> seq {
  return receiver == args ? ^^{ true } : ^^{ false };
} consteval recv_is!(this auto&&, ...) = recv_is;
consteval auto nrecv(seq receiver, seq) -> seq { return ^^{ \(std::meta::reflect_constant(receiver.size())) }; } consteval nrecv!(...) = nrecv; consteval nrecv!(this auto&&, ...) = nrecv;

struct In { int v; };
struct S { int v; In b; S* self; constexpr const S& me() const { return *this; } };
constexpr S a{1, {2}, nullptr};
constexpr S arr[2] = {{1, {2}, nullptr}, {3, {4}, nullptr}};
constexpr const S* p = &a;
constexpr int i = 0;

// The receiver is a postfix-expression: everything that `.name` would apply
// to in ordinary C++.
static_assert(a.recv_is!(a));
static_assert(a.b.recv_is!(a.b));                       // not just `b`
static_assert(arr[1].recv_is!(arr[1]));
static_assert(a.me().recv_is!(a.me()));
static_assert(a.me().b.recv_is!(a.me().b));
static_assert(S{}.recv_is!(S{}));
static_assert((a).recv_is!((a)));                       // parentheses are part of it
static_assert((i ? a : a).recv_is!((i ? a : a)));
static_assert(arr[i + 1].b.recv_is!(arr[i + 1].b));

// Operators of lower precedence to the left are not part of the receiver:
// `a + b.f!()` has receiver `b`.
consteval auto value(seq receiver, seq) -> seq { return ^^{ (\(receiver)).v }; } consteval value!(this auto&&, ...) = value;
static_assert(1 + a.value!() == 2);                     // 1 + (a.v)
static_assert(-a.value!() == -1);                       // -(a.v)
static_assert(10 * arr[1].value!() == 30);
static_assert(!a.nrecv!() == false);                    // receiver `a`: one token
static_assert(a.b.nrecv!() == 3);                       // a . b

// The arrow form: the receiver is still the tokens left of the arrow.
static_assert(p->recv_is!(p));
static_assert(a.self->recv_is!(a.self));
static_assert((&a)->recv_is!((&a)));

// Tokens as written: nothing is normalised, evaluated or resolved.
#define OBJ a
static_assert(OBJ.recv_is!(a));                         // after preprocessing, as everywhere
static_assert(std::string_view(a.b.recv!()) == display_string_of(^^{ a.b }));
static_assert(a.b.nrecv!() == 3);

// The result of one invocation can be the receiver of the next.  Since
// expansions are spliced (2026-12-02), the receiver tokens of the second
// invocation are the expansion of the first.
// (Not named `self`: S has a member of that name, and a member comes first.)
consteval auto same(seq receiver, seq) -> seq { return receiver; } consteval same!(this auto&&, ...) = same;
static_assert(a.same!().value!() == 1);
static_assert(a.same!().nrecv!() == 1);                 // a

// All three bracket forms, and args next to a receiver.
consteval auto plus(seq receiver, seq args) -> seq { return ^^{ ((\(receiver)).v + (\(args))) }; } consteval plus!(this auto&&, ...) = plus;
static_assert(a.plus!(10) == 11);
static_assert(a.plus![10] == 11);
static_assert(a.plus!{10} == 11);
static_assert(p->b.plus!(1 + 1) == 4);

// Statement and declaration positions work as in M4.
consteval auto declare_copy(seq receiver, seq args) -> seq {
  return ^^{ constexpr auto \(args) = \(receiver); };
} consteval declare_copy!(this auto&&, ...) = declare_copy;
a.b.declare_copy!(copy_of_b);
static_assert(copy_of_b.v == 2);

// The same function invoked without a receiver gets an empty `receiver`.
static_assert(nrecv!() == 0);
