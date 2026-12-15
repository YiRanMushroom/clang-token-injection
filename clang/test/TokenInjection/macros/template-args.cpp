// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fproc-macro -fexperimental-new-constant-interpreter -Wno-parentheses -fsyntax-only -verify %s

// Macro calls with explicit template arguments name<args>!(...) (T2-TMPLNAME,
// GCC M8 and cp_raw_macro_template_id): the name of raw-token macro templates
// calls the specialization that the arguments name, every template argument
// given (no deduction); expression macros select with the arguments
// (gcc/token-injection/macro-expr-template-id-*.cpp).

#include <meta>

using seq = std::meta::token_sequence;

// Raw-token macro templates, the arguments as constants.
template <class T>
consteval seq size_of(seq, seq) { return ^^{ sizeof(\(^^T)) }; } template <class T> consteval size_of!(...) = size_of<T>; // #size_of
static_assert(size_of<long long>!() == sizeof(long long));
static_assert(size_of<char>! == 1);                    // without a bracket

template <int N, int M = 10>
consteval seq add(seq, seq args) { // #add
  return ^^{ ((\(args)) + \(std::meta::reflect_constant(N + M))) };
} template <int N, int M = 10> consteval add!(...) = add<N, M>; // expected-note {{couldn't infer template argument 'N'}}
static_assert(add<1>!(2) == 13);                       // M defaulted
static_assert(add<1, 0>![2] == 3);

// Qualified, also where a declaration starts (the shape of
// gtl::implement_wire<T>!();).
namespace lib {
template <class T>
consteval seq declare_zero(seq, seq) {
  return ^^{ static constexpr \(^^T) zero{}; };
} template <class T> consteval declare_zero!(...) = declare_zero<T>;
}
lib::declare_zero<int>!();
static_assert(zero == 0);
struct S {
  lib::declare_zero<long>!()
};
static_assert(S::zero == 0L);
void f() {
  lib::declare_zero<short>!();
  static_assert(zero == 0);
}

// In a template: template arguments that depend on its parameters are
// ill-formed by default (restrictive 3a.5, P3294 bb3efe0).
template <class T>
constexpr int in_template() { return size_of<T>!() + add<sizeof(T)>!(0); } // expected-error {{its template arguments depend on a template parameter}} expected-error {{its template arguments depend on a template parameter}}

// a < b > !(c) with a variable, a parameter or an enumerator a is a
// comparison.
enum { e };
constexpr bool cmp(int p, bool c) { return (p < 1 > !(c)) && (e < 1 > !(c)); }
static_assert(cmp(0, true) && !cmp(0, false));

// Errors.
int e1 = size_of!();          // expected-error {{no macro 'size_of!' accepts the arguments}}
                              // expected-note@#size_of {{candidate template ignored}}
int e2 = add<>!(1);           // expected-error {{no macro 'add!' accepts the arguments}}

consteval seq raw(seq, seq) { return ^^{ 0 }; } consteval raw!(...) = raw;
int e3 = raw<int>!();         // expected-error {{no macro 'raw!' accepts the arguments}}
int e4 = nothing<int>!(1);    // expected-error {{there is no macro 'nothing!'}}
