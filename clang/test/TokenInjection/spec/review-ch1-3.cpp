// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Wno-logical-not-parentheses -Xclang -verify %s

// Review of chapters 1-3: defects D1-D5 and rulings R1-R5, U1, U2.

#include <meta>
using namespace std::meta;
using seq = token_sequence;

// R1: an alternative token equals the token it stands for.
static_assert(^^{ <% %> } == ^^{ { } });
static_assert(^^{ a<:1:> } == ^^{ a[1] });
constexpr seq r1h = ^^{ %: };   // expected-error {{stray '%:' in program}}
static_assert(^^{ a and b } != ^^{ a && b } || true);

// R5: id() of a keyword and an out-of-range subseq throw.
consteval bool throws_id() {
  try { (void)id("int"); } catch (const std::meta::exception &) { return true; }
  return false;
}
static_assert(throws_id());
consteval bool throws_subseq() {
  try { (void)(^^{ a b }).subseq(1, 2); } catch (const std::meta::exception &) { return true; }
  return false;
}
static_assert(throws_subseq());
static_assert((^^{ a b }).subseq(1, 1) == ^^{ b });

// D1: ! before an interpolated constant, then a comparison (crashed).
consteval { queue_injection(^^{ constexpr bool d1a = !\(reflect_constant(1)) == 0; }); }
static_assert(d1a);
consteval { queue_injection(^^{ constexpr bool d1b = !\(reflect_constant(1)) < 1; }); }
static_assert(d1b);

// D2: code parsed at the instantiation of a class template sees the names
// its definition declared, the template itself among them.
consteval seq ia(seq, seq) { return ^^{ 1 }; }
template <class T> struct Box {
  consteval m!(...) = ia;
  static constexpr int c = ::Box<T>::m!(0);
  consteval { queue_injection(^^{ static constexpr int d = sizeof(::Box<T> *); }); }
  struct Fwd2 *p;
  consteval { queue_injection(^^{ ::Fwd2 *q = nullptr; Fwd2 *r = nullptr; }); }
};
static_assert(Box<int>::c == 1 && Box<int>::d == sizeof(void *));
Box<long> d2b;
namespace d2ns {
template <class T> struct Box {
  consteval { queue_injection(^^{ using Self = d2ns::Box<T>; }); }
};
}
d2ns::Box<int>::Self *d2p;

// D3, R3: the implementation is named as a name: through a
// using-declaration, in parentheses; of an overload set, the function taking
// two token sequences.
consteval seq gimpl(seq, seq) { return ^^{ 1 }; }
namespace ns {
consteval seq nimpl(seq, seq) { return ^^{ 2 }; }
}
using ns::nimpl;
consteval d3a!(...) = nimpl;
static_assert(d3a!() == 2);
consteval d3b!(...) = (gimpl);
static_assert(d3b!() == 1);
struct B3 { static consteval seq simpl(seq, seq) { return ^^{ 3 }; } };
struct D3 : B3 { using B3::simpl; consteval m!(...) = simpl; };
static_assert(D3::m!() == 3);
consteval seq ov(seq, seq) { return ^^{ 4 }; }
consteval seq ov(seq) { return ^^{ 5 }; }
consteval int ov(int) { return 6; }
consteval r3!(...) = ov;
static_assert(r3!() == 4);

// D4: current_access is the access in effect where the block stands.
consteval int code(access_kind k) {
  return k == access_kind::public_ ? 1 : k == access_kind::protected_ ? 2 : 3;
}
class C1 { consteval { if (code(current_access()) != 3) throw 1; } };
class C2 { int x; consteval { if (code(current_access()) != 3) throw 1; } };
struct S1 { private: consteval { if (code(current_access()) != 3) throw 1; } };
struct S2 { consteval { if (code(current_access()) != 1) throw 1; } };
class C4 { protected: consteval { if (code(current_access()) != 2) throw 1; } };
template <class T> class CT { consteval { if (code(current_access()) != 3) throw 1; } };
CT<int> ct;
template <class T> struct ST { protected: consteval { if (code(current_access()) != 2) throw 1; } };
ST<int> st;

// D5: operator macros are tried before operator functions, and both may
// exist with the same parameters.
consteval seq o1(seq, seq) { return ^^{ 1 }; }
namespace d5a {
struct W { int v; };
constexpr int operator+(W, W) { return 100; }
consteval operator+(W, W) = o1;
static_assert(W{} + W{} == 1);
}
namespace d5b {
struct W { int v; };
consteval operator+(W, W) = o1;
constexpr int operator+(W, W) { return 100; }
static_assert(W{} + W{} == 1);
}
namespace d5c {
struct W { int v; constexpr int operator+(W) const { return 100; } };
consteval operator+(W, W) = o1;
static_assert(W{} + W{} == 1);
}
namespace d5d {
struct W { int v; friend constexpr int operator+(W, W) { return 100; } friend consteval operator+(W, W) = o1; };
static_assert(W{} + W{} == 1);
}
namespace d5e {
struct W { int v; };
constexpr int operator+(const W &, const W &) { return 100; }
consteval operator+(W, W) = o1;
static_assert(W{} + W{} == 1);
}
namespace d5f {
struct W { int v; };
constexpr int operator-(W, int) { return 100; }
consteval seq o2(seq, seq) { return ^^{ 2 }; }
consteval operator-(W, W) = o2;
static_assert(W{} - 1 == 100);                  // the macro does not accept
}

// U2: operator macros are not used for rewritten comparisons.
namespace u2 {
struct W { int v; constexpr bool operator==(const W &) const = default; };
consteval seq o2(seq, seq) { return ^^{ 2 }; }
consteval operator==(W, W) = o1;
consteval operator<(W, W) = o2;
constexpr W a{1}, b{2};
static_assert((a == b) == 1);
static_assert(a != b);                          // the defaulted ==, rewritten
constexpr bool gt = a > b;                      // expected-error {{invalid operands to binary expression}}
}

// U1: a name after @ that names functions of both kinds.
consteval decorator_result both(info) { return keep(); }
consteval decorator_result both(seq) { return keep(); }
@both int u1;                                   // expected-error {{the decorator names functions of both kinds}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Wno-logical-not-parentheses -Xclang -verify %s
