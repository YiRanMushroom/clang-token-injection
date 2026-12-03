// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter

// CWG3153: only a defaulted function that is not user-provided is
// immediate-escalating. A constructor defaulted after its first declaration
// does not escalate, so a consteval-only value in a default member
// initializer it uses is an error (GCC g++.dg/reflect/cwg3153-2.C).

using info = decltype(^^void);

struct M {
  info i = ^^int; // expected-error {{consteval-only value outside an immediate function context}}
  M();
};
M::M() = default; // expected-note {{in defaulted default constructor for 'M' first required here}}

// Defaulted on its first declaration: escalates to an immediate function.
struct D {
  info i = ^^int;
  D() = default;
};
consteval bool okD() { return D{}.i == ^^int; }
static_assert(okD());

consteval int f() { return 1; }
struct C {
  int n = f();
  C();
};
C::C() = default; // a constant immediate invocation is fine
