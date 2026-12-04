// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fproc-macro -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fproc-macro -fexperimental-new-constant-interpreter -fsyntax-only -verify -fti-splice-stress %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fproc-macro -fexperimental-new-constant-interpreter -fsyntax-only -verify -fmacro-lookup=lexical -DLEXICAL %s

// Receiver macro calls obj.name!(...) (T2-RECV): the parts of the GCC
// receiver tests that need no expression macros (T2-OPER), and where Clang
// differs from GCC on purpose (recon/clang/gcc-divergences.md).

#include <meta>

using seq = std::meta::token_sequence;

consteval seq nrecv(seq r, seq) { return ^^{ \(std::meta::reflect_constant(r.size())) }; }
consteval seq same(seq r, seq) { return r; }
consteval seq none(seq, seq) { return ^^{}; }
consteval seq get_a(seq, seq) { return ^^{ a }; }
consteval seq v_of(seq r, seq) { return ^^{ (\(r)).v }; }

struct S { int v; };
constexpr S a{1};
constexpr const S &id(const S &s) { return s; }

// The receiver: the tokens as written in the layer of its first token.
static_assert(a.nrecv!() == 1);
static_assert(id(a.same!()).nrecv!() == 9);   // id ( a . same ! ( ) )
static_assert(id(a none!()).nrecv!() == 8);
// Starting inside an expansion: the rest of it, then what follows the call.
static_assert(get_a!().nrecv!() == 1);
static_assert(a.same!().nrecv!() == 1);
static_assert(a.same!().v_of!() == 1);
// sizeof (obj).m!(): the parenthesized operand starts the postfix-expression.
static_assert(sizeof (a).v_of!() == sizeof(int));
// 'template' after the dot is skipped; qualified names are looked up as
// written.
namespace lib { consteval seq twice(seq r, seq) { return ^^{ ((\(r)) * 2) }; } }
constexpr int n = 4;
static_assert(n.template nrecv!() == 1 && n.lib::twice!() == 8 &&
              n.::lib::twice!() == 8);

// Friend macros of the class of the receiver and of its bases come first
// (not under -fmacro-lookup=lexical).
consteval seq half(seq r, seq) { return ^^{ 100 }; }
namespace Own_macros {
consteval seq half(seq r, seq) {
  return std::meta::macro_receiver_is_arrow() ? ^^{ ((\(r))->v / 2) }
                                              : ^^{ ((\(r)).v / 2) };
}
}
struct Own {
  int v;
  friend consteval seq Own_macros::half(seq, seq);
};
struct Derived : Own {};
constexpr Own own{8};
constexpr Derived der{{6}};
constexpr const Own *pown = &own;
#ifndef LEXICAL
static_assert(own.half!() == 4 && der.half!() == 3 && pown->half!() == 4);
// With '.', a pointer has no class: the macro in scope.
static_assert(pown.half!() == 100);
// obj.C::name!(...): the friend macros of C, a base of the class.
static_assert(der.Own::half!() == 3);
constexpr int e1 = a.Own::half!(); // expected-error {{'Own' is not a member of class 'const S'}}
#else
static_assert(own.half!() == 100 && der.half!() == 100);
#endif

// Statement position: the expansion replaces the statement, and a ';'
// after the call goes with it if the expansion ends with one.
consteval seq bind(seq r, seq args) { return ^^{ auto &\(args) = \(r); }; }
consteval seq copy(seq r, seq args) { return ^^{ auto \(args) = \(r); }; }
consteval seq add(seq r, seq args) { return ^^{ \(r) += \(args); }; }
constexpr int statements() {
  S s{1};
  s.bind!(ref);
  ref.v = 2;
  s.v.add!(3)
  if (s.v == 5) s.v.add!(1); else s.v.add!(100);
  // b7: braces are brackets; GCC stops at '{' (KNOWN_ISSUES 62).
  S{4}.copy!(k);
  return s.v * 10 + k.v;
}
static_assert(statements() == 64);

// Namespace scope: a receiver call that starts a declaration.
a.bind!(global_ref);
static_assert(&global_ref == &a);

// b20: at class scope too (GCC has no member position, KNOWN_ISSUES 65).
consteval seq member(seq r, seq args) { return ^^{ int \(args) = (\(r)).v; }; }
struct WithMember {
  a.member!(m);
};
static_assert(WithMember{}.m == 1);

// A type-specifier-seq starting with name.m!(...) (GCC kind -3).
consteval seq type_of(seq r, seq) { return ^^{ decltype(\(r)) }; }
using T0 = a.type_of!();
static_assert(__is_same(T0, const S));

// b13: an invalid receiver makes the call erroneous without evaluating it:
// one error (GCC reports the receiver twice, KNOWN_ISSUES 64).
consteval seq boom(seq, seq) { return ^^{ reported_if_expanded }; }
constexpr int e2 = undeclared.boom!(); // expected-error {{use of undeclared identifier 'undeclared'}}
void stmt() {
  undeclared.boom!(); // expected-error {{use of undeclared identifier 'undeclared'}}
}

// In a template the call is expanded at the definition (T3-DEPMAC).
template <class T> constexpr int in_template(T t) { return t.v_of!() + t.nrecv!(); }
static_assert(in_template(a) == 2);
