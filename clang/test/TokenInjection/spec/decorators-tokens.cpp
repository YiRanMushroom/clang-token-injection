// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics

// Spec 13.2: a decorator with a token sequence parameter runs before the
// declaration is parsed, on its tokens.
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

consteval void check(bool b) {
  if (!b)
    throw 0;
}

// The example of 13.2.
consteval decorator_result make_static(seq decl) {
  return replace(^^{ static inline \(decl) });
}
struct S {
  @make_static int counter = 0;        // parsed: static inline int counter = 0;
};
static_assert(__is_same(decltype(&S::counter), int *));

// The tokens: the declaration itself, without the decorators and attributes.
consteval decorator_result want_x(seq decl) {
  check(decl == ^^{ int x = 1; });
  return keep();
}
consteval decorator_result plain(info) { return keep(); }
@plain @want_x [[maybe_unused]] int x = 1;

// Up to the '}' of a function body; the next declaration is not among them.
consteval decorator_result want_f(seq decl) {
  check(decl == ^^{ int f() { return 1; } });
  return keep();
}
@want_f int f() { return 1; }
int after_f = f();

consteval decorator_result want_class(seq decl) {
  check(decl == ^^{ struct C { int a; void g() { } }; });
  return keep();
}
@want_class struct C { int a; void g() { } };
C c{1};

// On a template: with the head before it, without it after.
consteval decorator_result want_head(seq decl) {
  check(decl == ^^{ template <class T> struct X { }; });
  return keep();
}
@want_head template <class T> struct X { };
consteval decorator_result want_nohead(seq decl) {
  check(decl == ^^{ struct Y { }; });
  return keep();
}
template <class T> @want_nohead struct Y { };
X<int> xi;
Y<int> yi;

// discard(): nothing is parsed.
consteval decorator_result gone(seq) { return discard(); }
@gone int g1 = 1;
int g1 = 2;

// then: at once on the tokens, or later on the parsed entity.
consteval decorator_result strip_final(seq decl) {
  check(decl == ^^{ struct Player final { }; });
  return replace(^^{ struct Player { }; });
}
consteval decorator_result add_id(info) { return add_members(^^{ int id = 0; }); }
consteval decorator_result entity(seq) {
  return then(^^strip_final).with_next(then(^^add_id));
}
@entity struct Player final { };
static_assert(!__is_final(Player));
static_assert(Player{}.id == 0);

// Several: those on the tokens first, each on what the previous left.
consteval decorator_result to_long(seq) { return replace(^^{ long z = 3; }); }
consteval decorator_result want_long(seq decl) {
  check(decl == ^^{ long z = 3; });
  return keep();
}
@plain @to_long @want_long int z = 3;
static_assert(__is_same(decltype(z), long));

// Decorators in the replacing tokens are handled as usual.
consteval decorator_result wrap(seq decl) { return replace(^^{ @add_id \(decl) }); }
@wrap struct W { };
static_assert(W{}.id == 0);

// Other results apply to the entity once it has been parsed.
consteval decorator_result members(seq) { return add_members(^^{ int m = 5; }); }
@members struct M { };
static_assert(M{}.m == 5);

// The other direction: from an info decorator, on the tokens of the
// declaration as they stand; its replace is that of chapter 11.
consteval decorator_result strip_final2(seq decl) {
  check(decl == ^^{ struct Player2 final { }; });
  return replace(^^{ struct Player2 { }; });
}
consteval decorator_result late(info) {
  return then(^^strip_final2);
}
@late struct Player2 final { };
static_assert(!__is_final(Player2));
consteval decorator_result keeps(seq decl) {
  check(decl == ^^{ int kept(int a) { return a; } });
  return keep();
}
consteval decorator_result late_fn(info) { return then(^^keeps); }
@late_fn int kept(int a) { return a; }

// The end of the declaration: a function with a class-key in its return type,
// alignas, a base clause with parentheses.
struct RS { };
consteval decorator_result want_fn_tokens(seq decl) {
  if (decl != ^^{ struct RS *rs_fn() { return nullptr; } }) throw 1;
  return keep();
}
@want_fn_tokens struct RS *rs_fn() { return nullptr; }
int after_rs_fn = 1;
consteval decorator_result want_aligned(seq decl) {
  if (decl != ^^{ int aligned_v{1}; }) throw 1;   // alignas is an attribute (13.2)
  return keep();
}
@want_aligned alignas(8) int aligned_v{1};
int after_aligned = aligned_v;
consteval decorator_result want_based(seq decl) {
  if (decl != ^^{ struct Based : decltype(RS()) { int b; }; }) throw 1;
  return keep();
}
@want_based struct Based : decltype(RS()) { int b; };
int after_based = Based{}.b;

// An info decorator brings in a token decorator: it receives the declaration
// with the members the decorators before it added.
consteval decorator_result am(info) { return add_members(^^{ static constexpr int added = 1; }); }
consteval decorator_result see(seq d) {
  check(d == ^^{ struct Q2 { static constexpr int added = 1; }; });
  return keep();
}
consteval decorator_result late3(info) { return then(^^see); }
@am @late3 struct Q2 { };
static_assert(Q2::added == 1);

// Spec 9.2: in a decorator, also one that takes tokens, queue_injection(ts)
// means define_outside(ts) and queue_injection(ns, ts) define_outside(ts, ns);
// they apply once the declaration has been parsed. queue_injection(c, ts)
// from a decorator of a member adds to its open class (2.2).
namespace qns { }
consteval decorator_result tq(seq) {
  queue_injection(^^{ constexpr int tq_after = 1; });
  queue_injection(^^qns, ^^{ constexpr int tq_ns = 2; });
  return keep();
}
consteval decorator_result tqb(seq) {
  queue_injection(^^{ constexpr int tqb_after = 4; });
  return keep();
}
consteval decorator_result tqn(info) { return then(^^tqb); }
@tq int tq1;
static_assert(tq_after == 1 && qns::tq_ns == 2);
namespace tqs {
  @tqn int tq2;           // brought in by an info decorator (13.2)
  static_assert(tqb_after == 4);
}
struct TQC;
consteval decorator_result tqm(seq) {
  queue_injection(^^TQC, ^^{ int tq_member = 3; });
  return keep();
}
struct TQC {
  @tqm int m;
};
static_assert(TQC{}.tq_member == 3);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
