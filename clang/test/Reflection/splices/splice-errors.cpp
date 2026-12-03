// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
//
// Ill-formed expression splices (R2A). The member-reference and lambda cases
// are adapted from bloomberg/clang-p2996@562409c79426
// (clang/test/Reflection/splice-expr-errors.cpp, Copyright 2024 Bloomberg
// Finance L.P.), with our diagnostics.

using info = decltype(^^int);

namespace member_reference {
struct S {
  int k;
  void fn2() {}
  void fn() {
    (void)[:^^k:]; // expected-error {{splice of non-static member 'k' must be the operand of '&' or the right-hand side of a member access}}
    [:^^S::fn2:](); // expected-error {{splice of non-static member 'fn2'}}
    (void)sizeof([:^^k:]); // An unevaluated operand may name a data member.
    (void)&[:^^S::fn2:];
  }
};
} // namespace member_reference

namespace enclosing_lambdas {
void fn() {
  int x = 1; // expected-note {{'x' declared here}}
  constexpr auto r = ^^x;

  (void)[]() -> decltype([:r:]) {
    return [:r:]; // expected-error {{splice of local entity 'x' for which there is an intervening lambda expression}}
  };
}
} // namespace enclosing_lambdas

namespace kinds {
constexpr int v = 0;
namespace N {}
template <class T> struct TS {};
template <class T> T vt = T();

int a = [:^^int:];        // expected-error {{cannot splice a type reflection as an expression}}
int b = [:^^N:];          // expected-error {{cannot splice a namespace reflection as an expression}}
int c = [:info{}:];       // expected-error {{cannot splice a null reflection as an expression}}
int d = template [:^^TS:]<int>; // expected-error {{cannot splice class template 'TS' as an expression}}
int e = [:^^vt:];         // expected-error {{splice of template 'vt' in an expression requires the 'template' keyword}}
int f = template [:^^v:]; // expected-error {{splice preceded by 'template' must designate a function, variable or concept template}}
int g = [:42:];           // expected-error {{splice operand must have type 'std::meta::info', not 'int'}}

info rt = ^^v; // #rt
int h = [:rt:]; // expected-error {{splice operand is not a constant expression}} \
                // expected-note {{read of non-constexpr variable 'rt'}}
                // expected-note@#rt {{declared here}}

int i = template [:^^vt:]<int>; // OK
} // namespace kinds

namespace member_access {
struct A { int a; };
struct B { int b; };
int x;
void f(A obj, A *p) {
  (void)obj.[:^^B::b:]; // expected-error {{'b' is not a member of 'A' or of one of its base classes}}
  (void)obj.[:^^x:];    // expected-error {{splice in a member access must designate a member of a class, not 'x'}}
  (void)obj.[:^^int:];  // expected-error {{splice in a member access must designate a member of a class, not a type reflection}}
  (void)obj->[:^^A::a:]; // expected-error {{member reference type 'A' is not a pointer; did you mean to use '.'?}}
  (void)p.[:^^A::a:];   // expected-error {{member reference type 'A *' is a pointer; did you mean to use '->'?}}
}
} // namespace member_access

namespace dependent {
template <info R> int get() {
  return [:R:]; // expected-error {{cannot splice a type reflection as an expression}}
}
int x = get<^^int>(); // expected-note {{in instantiation of function template specialization 'dependent::get<^^int>' requested here}}
} // namespace dependent
