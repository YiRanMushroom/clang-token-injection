// Converted from gcc/testsuite/g++.dg/token-injection/macro-expr-dependent.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1 §3.10, project form (macro_expr) — a macro_expr call that depends on a template parameter: the declaration is selected, and the impl evaluated, at instantiation
// Round 3: the expression macros are declared as consteval name!(params) = impl;
// (a receiver macro with this before its first parameter); the annotation
// form [[=std::meta::macro_expr(^^impl)]] is tested by the other macro-expr-* tests.
// PROJECT DESIGN (milestones-r1.md M8): "when the call depends on template
// parameters, selecting the declaration and expanding are postponed to
// instantiation (relies on M6's parsing during instantiation)".  This is the
// one thing raw-token macros cannot do (m7/receiver-in-template.C): two
// instantiations of one template may expand through different impls.

#include <meta>
#include <string_view>

using seq = std::meta::token_sequence;

consteval auto len_impl(seq receiver, seq args) -> seq {
  return ^^{ (\(receiver)).add(::std::string_view(\(args)).size()) };
}
consteval auto one_impl(seq receiver, seq) -> seq {
  return ^^{ (\(receiver)).add(1) };
}
struct LenLogger {
  int total = 0;
  constexpr int add(int n) { return total += n; }
  consteval debug!(this LenLogger&, std::string_view msg) = len_impl;
};
struct CountLogger {
  int total = 0;
  constexpr int add(int n) { return total += n; }
  consteval debug!(this CountLogger&, std::string_view msg) = one_impl;
};

// The object is type-dependent.
template <class T>
constexpr int use(T t) {
  t.debug!("hi");
  t.debug!("hello");
  return t.total;
}
static_assert(use(LenLogger{}) == 7);           // 2 + 5
static_assert(use(CountLogger{}) == 2);         // 1 + 1

constexpr auto lam = [](auto&& l) { return l.debug!("abcd"); };
static_assert(lam(LenLogger{}) == 4);
static_assert(lam(CountLogger{}) == 1);

// An argument is type-dependent: free declarations, overloads, ADL.
consteval auto i_impl(seq, seq args) -> seq { return ^^{ (static_cast<void>(\(args)), 'i') }; }
consteval auto d_impl(seq, seq args) -> seq { return ^^{ (static_cast<void>(\(args)), 'd') }; }
consteval tag!(int) = i_impl;
consteval tag!(double) = d_impl;
template <class T>
constexpr char tag_of(T v) { return tag!(v); }
static_assert(tag_of(1) == 'i');
static_assert(tag_of(1.0) == 'd');

// The impl still receives the tokens as written in the template (`v`, `t`),
// not anything substituted; its result is parsed in the instantiation.
consteval auto ntok_impl(seq, seq args) -> seq { return ^^{ \(args.size()) }; }
template <class T> consteval ntok!(T&&) = ntok_impl;
template <class T>
constexpr int tokens(T v) { return ntok!(v); }
static_assert(tokens(0) == 1 and tokens(LenLogger{}) == 1);

// The expansion of a call is parsed at the instantiation (every call in a
// block of a template waits with the rest of its block), but names are
// looked up as of the definition; argument-dependent lookup is done at the
// instantiation (round 3).
constexpr int helper(long) { return 1; }
consteval auto call_impl(seq, seq args) -> seq { return ^^{ helper(\(args)) }; }
template <class T> consteval call!(T) = call_impl;
template <class T>
constexpr int uses_helper(T v) { return call!(v) + call!(0); }
template <class T>
constexpr int uses_helper2(T v) { int r = call!(0); return r + call!(v); }
constexpr int helper(int) { return 2; }         // declared after the template
static_assert(uses_helper(0L) == 2);            // looked up as of the definition: helper(long) twice
static_assert(uses_helper2(0L) == 2);           // likewise

// Round 3: not dependent, but in a template: waits for the instantiation;
// a template that is not instantiated gets no diagnostic.
template <class T>
int never_instantiated() {
  LenLogger l;
  return l.no_such!("x");
}

// At instantiation the member `debug` is not a macro, so it is ignored,
// and no macro `debug` is in scope: an error.
struct Plain { int total = 0; void debug(std::string_view) {} };
template <class T>
constexpr int use2(T t) { t.debug!("hi"); return t.total; }
constexpr int plain = use2(Plain{});

// `t.name!(...)` with a type-dependent `t` (user decision 2026-12-02):
// nothing is decided at the definition.  At instantiation the member
// macros of T come first, then the raw-token macro in scope.
consteval auto debug2(seq receiver, seq) -> seq { return ^^{ ((\(receiver)).total + 1000) }; }
struct HasDebug2 {
  int total = 0;
  constexpr int add(int n) { return total += n; }
  consteval debug2!(this HasDebug2&) = one_impl;
};
template <class T>
constexpr int which(T t) { return t.debug2!(); }
struct NoDebug2 { int total = 5; };
static_assert(which(HasDebug2{}) == 1);         // the member macro
static_assert(which(NoDebug2{}) == 1005);       // the raw-token macro

// Template parameter names in the tokens are bound at instantiation.
template <class T, int N> constexpr char a1() { return tag!(T{} + N); }
static_assert(a1<int, 1>() == 'i' && a1<double, 2>() == 'd');

// Class template: default member initializer, member function, member
// template.
template <class T> struct C {
  T v{};
  char k = tag!(v);
  constexpr char m() const { return tag!(v); }
  template <class U> constexpr char n(U u) const { return tag!(u + v); }
};
static_assert(C<int>{}.k == 'i' && C<double>{}.m() == 'd');
static_assert(C<int>{}.n(1.0) == 'd' && C<int>{}.n(1) == 'i');

// Generic lambda with implicit captures named in the arguments.
template <class T> constexpr char a2(T t) {
  int local = 0;
  auto l = [&](auto x) { return tag!(x + t + local); };
  return l(0);
}
static_assert(a2(1) == 'i' && a2(1.5) == 'd');

// A non-dependent call inside a template is selected and expanded at the
// definition.
template <class T> constexpr char a3() { return tag!(1); }
static_assert(a3<void>() == 'i');

// Statement position; the result used.
consteval auto get_impl(seq receiver, seq) -> seq { return ^^{ (\(receiver)).v }; }
struct H { int v; consteval get!(this const H&) = get_impl; };
template <class T> constexpr int a5(T t) { t.get!(); return t.get!() + 1; }
static_assert(a5(H{4}) == 5);

// A function parameter pack in the arguments: they are the substituted
// elements, not tokens parsed again (macro-expr-pack-args.C).
template <class... Ts> constexpr int cnt_helper(Ts...) { return sizeof...(Ts); }
consteval auto cnt_impl(seq, seq args) -> seq { return ^^{ ::cnt_helper(\(args)) }; }
template <class... Ts> consteval cnt!(Ts...) = cnt_impl;
static_assert(cnt!(1, 2, 3) == 3);
template <class... Ts> constexpr int a4(Ts... ts) { return cnt!(ts...); }
constexpr int packed = a4(1, 2, 3);
static_assert(packed == 3);

// expected-note@-62 {{in token sequence injected here}}
// expected-error@-63 {{macro 'debug' has not been declared}}
