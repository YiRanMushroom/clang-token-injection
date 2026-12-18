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

@nc consteval void *p(int);            // expected-error@18 {{cannot return value of type 'void *' from native function 'p'}}
@nc consteval int q(int *);             // expected-error@18 {{cannot pass argument of type 'int *' to native function 'q'}}
@nc consteval double bad(shape) { return 0; } // expected-error@18 {{decorator 'native_consteval' requires a function declared without a body}}
@nc consteval double len(const shape &); // expected-error@18 {{cannot pass argument of type 'const shape &' to native function 'len'}}
@nc consteval int &first(std::vector<int>); // expected-error@18 {{cannot return value of type 'int &' from native function 'first'}}
@nc consteval int nw(no_wire);           // expected-error@18 {{cannot pass argument of type 'no_wire' to native function 'nw'}}
@nc double not_consteval(shape);         // expected-error@18 {{decorator 'native_consteval' requires a 'consteval' function}}

struct S {
  @nc consteval double area(this S self); // expected-error@18 {{decorator 'native_consteval' cannot be applied to a member function}}
  @nc static consteval double st(shape);  // expected-error@18 {{decorator 'native_consteval' cannot be applied to a member function}}
};

@nc int variable = 0;                    // expected-error@18 {{decorator 'native_consteval' only applies to functions}}

// The decorator defines the function: a later definition is a redefinition.
@nc consteval int defined(int);
consteval int defined(int) { return 0; } // expected-error {{redefinition}}

// The native side.
@nci double impl_area(shape s) { return s.n; }       // OK
@nci template <class T> T impl_t(T t) { return t; }  // OK
@nci double impl_decl(shape);            // expected-error@20 {{decorator 'native_consteval_implementation' requires a function with a body}}
@nci consteval int impl_ce(int x) { return x; } // expected-error@20 {{decorator 'native_consteval_implementation' requires a function that is not 'consteval'}}
@nci int impl_ref(int &x) { return x; } // expected-error@20 {{cannot pass argument of type 'int &' to native function 'impl_ref'}}
@nci int impl_ptr(int *x) { return *x; } // expected-error@20 {{cannot pass argument of type 'int *' to native function 'impl_ptr'}}
@nci int *impl_rptr(int x) { return nullptr; } // expected-error@20 {{cannot return value of type 'int *' from native function 'impl_rptr'}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fsyntax-only -ferror-limit=0 -Xclang -verify %s
