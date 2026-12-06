// Converted from gcc/testsuite/g++.dg/token-injection/receiver-statement.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// Project design (milestones-r1.md M7): expr.name!(...) at the start of a
// statement is a statement macro, like name!(...) in M4: the expansion is
// parsed as statements and the ';' after the call belongs to it.

#include <meta>

using seq = std::meta::token_sequence;

// Not an expression.
consteval auto add(seq receiver, seq args) -> seq {
  return ^^{ do { \(receiver) += \(args); } while (false) };
} consteval add!(this auto&&, ...) = add;
// A declaration: visible after the call.
consteval auto bind(seq receiver, seq args) -> seq {
  return ^^{ auto& \(args) = \(receiver); };
} consteval bind!(this auto&&, ...) = bind;
consteval auto get(seq receiver, seq) -> seq { return ^^{ (\(receiver)) }; } consteval get!(this auto&&, ...) = get;
// `.` or `->`, as written.
consteval auto add_v(seq receiver, seq args) -> seq {
  if (std::meta::macro_receiver_is_arrow())
    return ^^{ do { (\(receiver))->v += \(args); } while (false) };
  return ^^{ do { (\(receiver)).v += \(args); } while (false) };
} consteval add_v!(this auto&&, ...) = add_v;

struct In { int v; };
struct S {
  int v; In in; In* p; int arr[2];
  In& self_in() { return in; }
  // No implicit *this: the receiver is written out.
  void bump() { this->v.add!(1); (*this).v.add!(10); this->in.v.add!(100); this->add_v!(1000); }
};

template <class T> void tmpl(T& t) { t.v.add!(5); t.in.v.add!(5); t.p->add_v!(1); }

int main() {
  S s{0, {0}, nullptr, {0, 0}};
  s.p = &s.in;
  s.v.add!(1);
  s.in.v.add!(2);
  s.p->v.add!(3);
  s.arr[1].add!(4);
  s.self_in().v.add!(5);
  (s).v.add![6];
  s.v.add!{7};
  if (s.v != 14 || s.in.v != 10 || s.arr[1] != 4) __builtin_abort();

  // One statement under if / else / for.
  if (s.v == 14) s.v.add!(1); else s.v.add!(100);
  if (s.v != 15) __builtin_abort();
  for (int i = 0; i < 3; ++i) s.v.add!(i);
  if (s.v != 18) __builtin_abort();

  // A declaration from the expansion.
  s.in.bind!(ref);
  ref.v = 50;
  if (s.in.v != 50) __builtin_abort();

  // A call that continues an expression is in expression position (M4,
  // decision 7), also at the start of a statement.
  s.v.get!() = 1;
  s.in.get!().v = 2;
  if (s.v != 1 || s.in.v != 2) __builtin_abort();
  // The statement macro is the last call; its receiver contains the first.
  s.in.get!().v.add!(1);
  if (s.in.v != 3) __builtin_abort();

  s.add_v!(1);
  s.p->add_v!(1);
  (&s)->add_v!(1);
  if (s.v != 3 || s.in.v != 4) __builtin_abort();

  s.bump();
  if (s.v != 1014 || s.in.v != 104) __builtin_abort();
  tmpl(s);
  if (s.v != 1019 || s.in.v != 110) __builtin_abort();
}
