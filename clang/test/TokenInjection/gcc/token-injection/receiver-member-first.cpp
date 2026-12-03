// Converted from gcc/testsuite/g++.dg/token-injection/receiver-member-first.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Project design (user decisions 2026-12-01 and 2026-12-02): `obj.name!(...)` looks at the member macros of the object's class first
//
//   (a) the class of obj (or a base) has member macros `name` (annotated
//       member functions, or a static consteval raw-token macro function):
//       those are used and nothing else is tried.  Members that are not
//       macros are ignored as if absent.
//   (b) otherwise a raw-token macro `name` found by unqualified lookup (M7);
//   (c) otherwise the free annotated functions, as name(obj, args...) (M8).
//
// A receiver that is not of class type goes straight to (b), (c).

#include <meta>

using seq = std::meta::token_sequence;

// A raw-token macro `debug` at namespace scope...
consteval auto debug(seq receiver, seq args) -> seq { return ^^{ 100 }; }
// ...and classes with and without a member of that name.
consteval auto member_impl(seq receiver, seq args) -> seq {
  return std::meta::macro_receiver_is_arrow() ? ^^{ ((\(receiver))->v + 1) } : ^^{ ((\(receiver)).v + 1) };
}
struct WithMember {
  int v;
  [[=std::meta::macro_expr(^^member_impl)]] friend decltype(auto) debug(const WithMember&) = default;
};
struct Derived : WithMember { };
struct Without { int v; };

constexpr WithMember w{1};
constexpr Derived d{{5}};
constexpr Without n{1};
static_assert(w.debug!() == 2);                 // (a): the member, not the global raw-token macro
static_assert(d.debug!() == 6);                 // (a): a member of a base
static_assert(n.debug!() == 100);               // (b)
static_assert(debug!() == 100);                 // no receiver: M4 as before
constexpr const WithMember* pw = &w;
constexpr const Without* pn = &n;
static_assert(pw->debug!() == 2);
static_assert(pn->debug!() == 100);
// Not a class: (b).
constexpr int i = 0;
static_assert(i.debug!() == 100 and pw.debug!() == 100);

// (a) has no fallback: the member is not viable for these arguments, and
// the raw-token macro (which takes any tokens) is not tried.
constexpr int e1 = w.debug!(1, 2);
constexpr int e2 = w.debug!(int + );
namespace Plain_macros { consteval auto raw(seq receiver, seq) -> seq { return ^^{ 7 }; } } // Members that are not macros are ignored; a raw-token friend macro is (a).
struct Plain {
  int debug;
  int size() const;
  friend consteval auto Plain_macros::raw(seq receiver, seq) -> seq;
};
consteval auto size(seq, seq) -> seq { return ^^{ 3 }; }
constexpr Plain p{};
static_assert(p.debug!() == 100);               // a data member: ignored, (b)
static_assert(p.size!() == 3);                  // an unannotated member function: ignored, (b)
static_assert(p.raw!() == 7);                   // a raw-token friend macro: (a)
static_assert(Plain_macros::raw!() == 7);       // and a macro under its qualified name (M4)
static_assert(n.size!() == 3);

// (c) unchanged: no member, no raw-token macro.
consteval auto free_impl(seq receiver, seq args) -> seq { return ^^{ ((\(receiver)).v * 10) }; }
[[=std::meta::macro_expr(^^free_impl)]] decltype(auto) times_ten(const Without&) = default;
[[=std::meta::macro_expr(^^free_impl)]] decltype(auto) times_ten(const WithMember&) = default;
static_assert(n.times_ten!() == 10 and w.times_ten!() == 10);

// Statement position: a statement macro only where the raw-token macro is
// meant.
consteval auto set(seq receiver, seq args) -> seq { return ^^{ \(receiver).v = \(args); }; }
consteval auto set_impl(seq receiver, seq args) -> seq { return ^^{ ((\(receiver)).v = 2 * (\(args))) }; }
struct Setter {
  int v;
  [[=std::meta::macro_expr(^^set_impl)]] friend decltype(auto) set(Setter&, int) = default;
};
constexpr int statements() {
  Without a{0};
  Setter s{0};
  a.set!(4);                                    // (b): statements, the `;` is part of the expansion
  s.set!(4);                                    // (a): an expression statement
  a.set!(s.v + 1)                               // (b)
  return a.v * 100 + s.v;
}
static_assert(statements() == 908);

// In a template the receiver's type may not be known: then everything
// is decided at instantiation, as for a hand-written call.
template <class T>
constexpr int in_template(const T& t) { return t.times_ten!(); }
struct OwnTimes {
  int v;
  [[=std::meta::macro_expr(^^member_impl)]] friend decltype(auto) times_ten(const OwnTimes&) = default;
};
static_assert(in_template(n) == 10);            // (c)
static_assert(in_template(OwnTimes{4}) == 5);   // (a)
template <class T>
constexpr int raw_in_template(const T& t) { return t.debug!(); }
static_assert(raw_in_template(w) == 2);         // (a)
static_assert(raw_in_template(n) == 100);       // (b)
template <class T>
constexpr int known_in_template(const T&) { return w.debug!(); }
static_assert(known_in_template(0) == 2);       // not dependent: (a)

// expected-error-re@-58 {{no matching function for call to 'debug{{.}}const WithMember{{.}}, int, int{{.}}'}}
// expected-error@-58 {{expected primary-expression before 'int'}}
// expected-error-re@-59 {{expected '{{.}}' to end the arguments of expression macro 'debug'}}
