// Converted from gcc/testsuite/g++.dg/token-injection/receiver-macros-only-neg.C by dg2lit.py
// XFAIL: *
// clang: needs expression macros consteval name!(params) = impl; (T2-OPER);
// clang: the raw-token parts are covered by TokenInjection/macros/receiver*.cpp.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify %s
// obj.name!(...): errors of the macros-only member rule.

#include <meta>

using seq = std::meta::token_sequence;

consteval seq one_impl(seq, seq) { return ^^{ 1 }; }

// A raw-token macro and an expression macro of the same name as friends of
// one class.
namespace Both_macros { consteval seq m(seq, seq) { return ^^{ 0 }; } }
struct Both {
  friend consteval seq Both_macros::m(seq, seq);
  friend consteval m!(this Both&, int) = one_impl;
};
Both b;
int e1 = b.m!(1);

// Friend macros were found: no fallback to namespace scope when the
// call does not match them.
consteval seq pick(seq, seq) { return ^^{ 5 }; }
struct Ann {
  friend consteval pick!(this Ann&, int) = one_impl;
};
Ann a;
int e2 = a.pick!("no");

// Neither a friend macro nor a macro in scope: the ordinary member
// function does not count.
struct Plain { int f() const { return 0; } int data; };
Plain p;
int e3 = p.f!();
int e4 = p.data!();

// A class qualifier: only that class.
struct Base { int g() const { return 0; } };
struct D : Base { };
D d;
int e5 = d.Base::g!();

// In a template the same errors come at instantiation.
template <class T> int use(T t) { return t.f!(); }
int e6 = use(Plain{});

// expected-error@-28 {{'Both' has both a raw-token macro and expression macros named 'm' as f}}
// expected-error-re@-20 {{no matching function for call to 'pick{{.}}Ann{{.}}, const char {{.}}3{{..}}'}}
// expected-error-re@-21 {{invalid conversion from 'const char{{.}}' to 'int' {{.}}-fpermissive{{.}}}}
// expected-error@-16 {{macro 'f' has not been declared}}
// expected-error@-16 {{macro 'data' has not been declared}}
// expected-error-re@-11 {{'int Base::g{{..}} const' is a member function: macros are declared at nam}}
// expected-note@-9 {{in token sequence injected here}}
// expected-error@-10 {{macro 'f' has not been declared}}
