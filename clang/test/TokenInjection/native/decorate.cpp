// recon/spec/behavior.md 4.3: what native_consteval_as and
// native_consteval_implementation_as require of the declaration.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -ferror-limit=0 -Xclang -verify %s

#include <meta>
#include <string>
#include <vector>

using namespace std::meta;

// A decorator that fails: the reason is given where the metafunction is
// called, the failure where the decorator is applied.
// expected-note@*:* 0+ {{}}

consteval decorator_result nc(info f) { return native_consteval_as(f, ""); }
consteval decorator_result nci(info f) {
  return native_consteval_implementation_as(f, "");
}

struct shape { int n; };
template <> struct std::meta::wire<shape> {
  static constexpr wire_data to(const shape &s) { return wire_data(s.n); }
  static constexpr shape from(const wire_data &d) { return {d.as<int>()}; }
};
struct no_wire { int n; };

@nc consteval double area(shape);                      // OK
@nc consteval std::vector<int> filled();               // OK
@nc consteval void nothing(int, std::string);          // OK: void as return type
@nc template <class T, int N> consteval double norm(std::vector<T>, int); // OK

@nc consteval void *p(int);            // expected-error@18 {{the return type 'void *' is a pointer: a pointer cannot be returned}}
@nc consteval int q(int *);             // expected-error@18 {{the parameter type 'int *' is a pointer: it crosses only through std::meta::translate_wire<int *>, which is not defined}}
@nc consteval double bad(shape) { return 0; } // expected-error {{the call of the decorator is not a constant expression}} expected-error@18 {{native_consteval: the function must be declared without a body}}
@nc consteval double len(const shape &); // expected-error@18 {{the parameter type 'const shape &' is a reference}}
@nc consteval int &first(std::vector<int>); // expected-error@18 {{the return type 'int &' is a reference}}
@nc consteval int nw(no_wire);           // expected-error@18 {{the parameter type 'no_wire' does not cross: std::meta::wire<no_wire> is not defined}}
@nc double not_consteval(shape);         // expected-error {{the call of the decorator is not a constant expression}} expected-error@18 {{native_consteval: the function must be consteval}}

struct S {
  @nc consteval double area(this S self); // expected-error {{the call of the decorator is not a constant expression}} expected-error@18 {{member functions are not supported}}
  @nc static consteval double st(shape);  // expected-error {{the call of the decorator is not a constant expression}} expected-error@18 {{member functions are not supported}}
};

@nc int variable = 0;                    // expected-error {{the call of the decorator is not a constant expression}} expected-error@18 {{not a function or function template}}

// The decorator defines the function: a later definition is a redefinition.
@nc consteval int defined(int);
consteval int defined(int) { return 0; } // expected-error {{redefinition}}

// The native side.
@nci double impl_area(shape s) { return s.n; }       // OK
@nci template <class T> T impl_t(T t) { return t; }  // OK
@nci double impl_decl(shape);            // expected-error {{the call of the decorator is not a constant expression}} expected-error@20 {{native_consteval_implementation: the function must have a body}}
@nci consteval int impl_ce(int x) { return x; } // expected-error {{the call of the decorator is not a constant expression}} expected-error@20 {{native_consteval_implementation: the function must not be consteval}}
@nci int impl_ref(int &x) { return x; } // expected-error@20 {{the parameter type 'int &' is a reference}}
@nci int impl_ptr(int *x) { return *x; } // expected-error@20 {{the parameter type 'int *' is a pointer: the native function has the type the program's argument is read as (std::meta::translate_wire<int *>::type)}}
@nci int *impl_rptr(int x) { return nullptr; } // expected-error@20 {{the return type 'int *' is a pointer: a pointer cannot be returned}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fsyntax-only -ferror-limit=0 -Xclang -verify %s
