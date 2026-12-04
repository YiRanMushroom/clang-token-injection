// Converted from gcc/testsuite/g++.dg/token-injection/receiver-lookup.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify %s
// P4380R1 §3.10, project form (receiver macro) — in expr.name!(...) the name is found by ordinary name lookup from the point of use, never as a member of the receiver's type
// PROJECT DESIGN (milestones-r1.md M7, 不做 "raw-token macros looked up by the
// receiver's type (member macros, ADL)").  The receiver's type plays no part:
// any macro visible by name can be "dotted" onto any expression, and a type
// mismatch shows only in the expanded code.  Selecting by type is what
// expression macro declarations are for (M8, m8/).

#include <meta>

using seq = std::meta::token_sequence;

consteval auto twice(seq receiver, seq) -> seq { return ^^{ ((\(receiver)) * 2) }; }
consteval auto get_v(seq receiver, seq) -> seq { return ^^{ (\(receiver)).v }; }

struct S { int v; };
constexpr S s{21};
constexpr int n = 4;

// Not a member of anything: works on a class object, an int, a literal.
static_assert(s.v.twice!() == 42);
static_assert(n.twice!() == 8);
// DECISION NEEDED: a literal receiver, `3.twice!()`.
// The pp-number `3.` swallows the dot, as in ordinary C++ (`3.f()` is not a
// member call).  Assumed: an error; write `(3).twice!()` or `3 .twice!()`.
constexpr int lit = 3.twice!();
static_assert((3).twice!() == 6);

// Unqualified lookup from the point of use: scopes, hiding, using.
namespace lib {
  consteval auto triple(seq receiver, seq) -> seq { return ^^{ ((\(receiver)) * 3) }; }
  struct T { int v; };
  constexpr int in_lib = n.triple!();
}
static_assert(lib::in_lib == 12);
constexpr int out1 = n.triple!();               // not visible here
namespace user {
  using lib::triple;
  static_assert(n.triple!() == 12);
}
// No ADL through the receiver: `t` is a lib::T, `triple` is still not found.
constexpr lib::T t{1};
constexpr int out2 = t.v.triple!();
constexpr int out3 = t.triple!();

// Members of the class of the receiver are not macros and are ignored.
struct HasMember {
  int v;
  constexpr int twice() const { return -1; }    // ordinary member function
  int get_v;                                    // data member named like a macro
};
constexpr HasMember hm{5, 0};
static_assert(hm.twice() == -1);                // ordinary call
static_assert(hm.v.twice!() == 10);             // the macro: int has no members
constexpr int m1 = hm.twice!();                 // the member function is not a macro: ignored, and `hm * 2` is the error
static_assert(hm.get_v!() == 5);                // the data member is ignored too

// Macros are declared at namespace scope; a class associates one with
// itself by a friend declaration, and the receiver form looks at the friend
// macros of the class of the object first (user decision 2026-12-02).
namespace Own_macros {
  consteval auto half(seq receiver, seq) -> seq { return ^^{ ((\(receiver)).v / 2) }; }
}
struct Own {
  int v;
  friend consteval auto Own_macros::half(seq receiver, seq) -> seq;
  constexpr int use() const { return (*this).half!(); }
  // No implicit this, and the friend declaration does not make the name
  // visible to the plain form.
  constexpr int bad() const { return half!(); }
};
static_assert(Own{8}.half!() == 4 and Own{8}.use() == 4);
constexpr int out5 = Own::half!(ignored);       // round 3: the friend macro of Own, no receiver: an error in the expansion
static_assert(Own_macros::half!(ignored) == 0);

// A qualified name after the dot is looked up as such (receiver-qualified.C).
constexpr int q1 = n.lib::triple!();
constexpr int q2 = n.::twice!();
constexpr int q3 = n.template twice!();         // M8: the keyword is skipped; this is n.twice!()

// A type mismatch is an error in the expanded code.
constexpr int mm = n.get_v!();                  // int has no member v
// TODO(diag): a note "in expansion of macro get_v" at the invocation.

// A block-scope variable does not hide a macro: the plain form and the
// receiver form look for macros only (user decision 2026-12-02).
constexpr int not_hidden() {
  int twice = 0;
  return n.twice!() + twice;
}
static_assert(not_hidden() == 8);

// clang: Clang's wording.
// expected-error@28 {{invalid suffix 'twice' on floating constant}}
// clang: Clang's wording (T2-CALL).
// expected-error@38 {{use of undeclared identifier 'triple'}}
// expected-error@45 {{use of undeclared identifier 'triple'}}
// clang: no expression macros yet (T2-OPER): not found.
// expected-error@46 {{use of undeclared identifier 'triple'}}
// expected-note@57 {{in expansion of macro 'twice'}}
// clang: Clang's wording; an error in the expansion is reported at the call.
// expected-error@57 {{invalid operands to binary expression ('const HasMember' and 'int')}}
// expected-error@72 {{use of undeclared identifier 'half'}}
// clang: Clang's wording; an error in the expansion is reported at the call.
// expected-note@75 {{in expansion of macro 'half'}}
// expected-error@75 {{expected expression}}
// expected-note@76 {{in expansion of macro 'half'}}
// clang: Clang's wording; an error in the expansion is reported at the call.
// expected-error@76 {{expected expression}}
// expected-note@84 {{in expansion of macro 'get_v'}}
// clang: Clang's wording; an error in the expansion is reported at the call.
// expected-error@84 {{member reference base type 'const int' is not a structure or union}}
