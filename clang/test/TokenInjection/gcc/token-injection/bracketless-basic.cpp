// Converted from gcc/testsuite/g++.dg/token-injection/bracketless-basic.C by dg2lit.py
// XFAIL: *
// clang: needs expression macros (E::twice!, free_twice!; T2-OPER) and the
// clang: deferral of dependent receivers in templates (g; T3-DEPMAC). The
// clang: rest is in clang/test/TokenInjection/macros/bracketless.cpp.
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// Bracketless macro calls (user decision 2026-12-02): `expr.name!` and
// `expr->name!` not followed by `(`, `[` or `{` are `expr.name!()` with
// empty arguments.  If no macro is found and the class of the object has a
// static constexpr std::meta::token_sequence member `name`, its tokens
// replace `name !`.  Plain `name!` for a macro function is `name!()`.
#include <meta>
using seq = std::meta::token_sequence;

struct P { int y; };
struct S {
  int v;
  P p;
  const P* pp;
  int arr[3];
  constexpr int get() const { return v; }
  static constexpr auto getter = ^^{ get() };
  static constexpr seq field = ^^{ v };
};
consteval seq val(seq r, seq) { return ^^{ (\(r)).v }; }
consteval seq sub(seq r, seq) { return ^^{ (\(r)).p }; }
consteval seq ptr(seq r, seq) { return ^^{ (\(r)).pp }; }
consteval seq arr(seq r, seq a) { return a.empty() ? ^^{ (\(r)).arr } : ^^{ ((\(r)).arr[\(a)] * 100) }; }
consteval seq one(seq, seq a) { return a.empty() ? ^^{ 1 } : ^^{ (\(a)) }; }
consteval seq expr_impl(seq r, seq) { return ^^{ ((\(r)).v * 2) }; }
struct E { int v; [[=std::meta::macro_expr(^^expr_impl)]] friend decltype(auto) twice(const E&) = default; };
[[=std::meta::macro_expr(^^expr_impl)]] decltype(auto) free_twice(const S&) = default;

constexpr P p0{9};
constexpr S x{5, {7}, &p0, {1, 2, 3}};
static_assert(x.val! + 1 == 6);
static_assert(x.sub!.y == 7);
static_assert(x.ptr!->y == 9);
static_assert(x.arr![0] == 100);	// bracket form: args are `0`
static_assert((x.arr!)[1] == 2);	// bracketless, then a subscript
static_assert(x.val! == 5);

// `x.name! != y`: `!` then `!=`, a bracketless call followed by `!=`.
static_assert(x.val! != 4);
// `x.name!= y` and `x.name!=y`: the lexer gives `!=`; the ordinary
// comparison `x.name != y`, no macro call.
static_assert(x.v!= 4);
static_assert(x.v!=4);
// `x.name! = y`: a bracketless call followed by an assignment.
constexpr int f() { S s = x; s.val! = 4; s.field! = s.v + 1; int r = s.val!; return r; }
static_assert(f() == 5);

// Token-sequence members.
static_assert(x.getter! == 5);		// x.get()
static_assert(x.field! == 5 and (&x)->field! == 5);

// Plain form and expression macros.
static_assert(one! + one!(2) == 3);
static_assert(E{4}.twice! == 8 and x.free_twice! == 10);

// Dependent receivers are deferred.
template <class T> constexpr int g(T t) { return t.val! + t.getter! + t.field!; }
static_assert(g(x) == 15);

int main() {}
