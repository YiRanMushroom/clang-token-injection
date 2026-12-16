// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify=def %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -verify=withopt -DWITH_OPTION %s

// Restrictive 3a.5 (P3294 cfc54eb): in a part read at the definition, a dependent argument
// at a position whose type is an unconstrained placeholder, in the only
// declaration found that reaches the position and takes the call's number of
// arguments, accepts any type: it is bound as if by '...' and the macro is
// chosen at the definition. At any other written type, or when more than one
// declaration reaches the position, the call is ill-formed. Without the
// option a function body is such a part; with it a body that calls a macro
// is read at the instantiation, with the actual types. A declaration is read
// at the definition in both modes (R2 K2).
#include <meta>
using seq = std::meta::token_sequence;
template <class T> concept Integral = __is_integral(T);
consteval seq dbg_impl(seq, seq a) { return ^^{ (\(a)) + 1 }; }
consteval dbg!(const auto&) = dbg_impl;
template <class T> constexpr T f(T t) { return dbg!(t); }
static_assert(f(2) == 3 && f(2.5) == 3.5);

consteval seq two_a(seq, seq) { return ^^{ 1 }; }
consteval seq two_b(seq, seq) { return ^^{ 2 }; }
consteval two!(auto) = two_a;
consteval two!(auto, auto) = two_b;
template <class T> constexpr int h(T t) { return two!(t) + two!(t, t) * 10; }
static_assert(h(0) == 21);

consteval seq show_any(seq, seq) { return ^^{ 1 }; }
consteval seq show_n(seq, seq) { return ^^{ 2 }; }
consteval show!(const auto&) = show_any;
consteval show!(const auto&, int) = show_n;
template <class T> constexpr int k(T t) { return show!(t, 1); }
static_assert(k('c') == 2);

consteval seq fwd_impl(seq, seq a) { return ^^{ sizeof(\(a)) }; }
consteval fwd!(auto&&) = fwd_impl;
template <class T> constexpr unsigned long s(T t) { return fwd!(t); }
static_assert(s('c') == 1);

consteval seq sq_impl(seq, seq a) { return ^^{ (\(a)) * (\(a)) }; }
consteval sq!(int) = sq_impl;
template <class T> constexpr int g(T t) { return sq!(t); } // def-error {{the call of macro 'sq!' cannot be expanded here: choosing the macro needs a type that depends on a template parameter}}

consteval seq in_impl(seq, seq) { return ^^{ 0 }; }
consteval in!(Integral auto) = in_impl;
template <class T> constexpr int i(T t) { return in!(t); } // def-error {{the call of macro 'in!' cannot be expanded here}}

struct Pt { int x; };
consteval seq p_impl(seq, seq) { return ^^{ 0 }; }
consteval pt!(const auto&) = p_impl;
consteval pt!(Pt) = p_impl;
template <class T> constexpr int j(T t) { return pt!(t); } // def-error {{the call of macro 'pt!' cannot be expanded here}}

template <class T> constexpr auto fd(T t) -> decltype(dbg!(t));
template <class T> constexpr auto fd(T t) -> decltype(dbg!(t)) { return t + 1; }
static_assert(fd(2) == 3);
template <class T> auto gd(T t) -> decltype(sq!(t)); // def-error {{the call of macro 'sq!' cannot be expanded here}} withopt-error {{the call of macro 'sq!' cannot be expanded here}}

// A pack argument (R2 K8): one dependent-choice error per call, wherever the
// call stands (after a '(' it is first read as a possible type), and nothing
// else; with the option each element's copy is read with its type.
constexpr int sum(auto... v) { return (0 + ... + v); }
template <class... Ts> constexpr int pf(Ts... ts) { return (sq!(ts) * ...); }      // def-error {{the call of macro 'sq!' cannot be expanded here}}
template <class... Ts> constexpr int pl(Ts... ts) { return (... + sq!(ts)); }      // def-error {{the call of macro 'sq!' cannot be expanded here}}
template <class... Ts> constexpr int pe(Ts... ts) { return sum((sq!(ts) + 1)...); } // def-error {{the call of macro 'sq!' cannot be expanded here}}

#ifdef WITH_OPTION
static_assert(pf(2, 3) == 36 && pl(2, 3) == 13 && pe(2, 3) == 15);
static_assert(g(3) == 9 && i(1) == 0 && j(1) == 0);
#endif
