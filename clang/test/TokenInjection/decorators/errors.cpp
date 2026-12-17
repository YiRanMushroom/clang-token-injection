// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -fexperimental-new-constant-interpreter -fsyntax-only -Xclang -verify %s

// Errors of decorators (T4-DEC; texts of the GCC implementation).

#include <meta>

using namespace std::meta;

consteval decorator_result keeps(info) { return keep(); }
consteval int not_a_result(info) { return 0; }
consteval decorator_result adds(info) { return add_members(^^{ int m; }); }
consteval decorator_result finalizes(info) { return on_finalize(^^keeps); }
consteval decorator_result throws(info) { throw 1; }
struct Obj { int k; };

// One entity per decorated declaration.
@keeps int a1, a2; // expected-error {{a decorated declaration must declare a single entity; split it into separate declarations}}
@keeps struct S1 { } s1; // expected-error {{a decorated declaration must declare a single entity}}
struct Holder {
  @keeps int m1, m2; // expected-error {{a decorated declaration must declare a single entity}}
};

// The result.
@not_a_result struct B1 { }; // expected-error {{a decorator must return 'std::meta::decorator_result', not 'int'}}
@adds int f1(); // expected-error {{'add_members' applies to the definition of a class}}
@finalizes struct B2 { }; // on_finalize (T4-ADD): fine
@throws struct B3 { }; // expected-error {{the call of the decorator is not a constant expression}} expected-note {{in call to 'throws(}}
                       // expected-note@14 {{uncaught exception of type 'int'}}

// A failing decorator stops the decorators of the declaration.
consteval decorator_result counts(info cls) {
  int n = nonstatic_data_members_of(cls, access_context::unchecked()).size();
  return add_members(^^{ int seen = \(reflect_constant(n)); });
}
@not_a_result @counts struct B4 { }; // expected-error {{a decorator must return}}
static_assert(sizeof(B4) == 1);

// Grammar.
@1 struct G1 { }; // expected-error {{expected a name or '(' after '@'}}
@keeps.x struct G2 { }; // expected-error {{a decorator is a name, possibly qualified and with template arguments, and at most one call of it}}
@(keeps) struct G3 { };

// Declarations that declare no entity.
@keeps static_assert(true); // expected-error {{a static_assert-declaration cannot be decorated}}
namespace N { int x; }
@keeps using N::x; // expected-error {{a using-declaration cannot be decorated}}
@keeps; // expected-error {{a decorator must be followed by a declaration}}

// Per specialization (spec 12.2, 12.4): class templates, members and nested
// classes of class templates run on each specialization.
template <class T> @keeps struct T1 { };
template <class T> struct T2 {
  @keeps int m;
  @keeps struct In { };
};
T1<int> t1;
T2<int> t2;

// queue_injection into another class that is only declared.
struct Other; // expected-note {{'Other' has no definition}}
consteval decorator_result other(info) {
  queue_injection(^^Other, ^^{ int z; });
  return keep();
}
@other struct B5 { }; // expected-error@-3 {{cannot inject declarations into class 'Other'}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -Xclang -fdecorators -fexperimental-new-constant-interpreter -fsyntax-only -Xclang -verify %s
