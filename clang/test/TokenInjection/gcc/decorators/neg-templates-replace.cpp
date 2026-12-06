// Converted from gcc/testsuite/g++.dg/decorators/neg-templates-replace.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// Errors for function and variable templates whose decorators replace them
// (std::meta::replace from a decorator before the template-head): uses that
// only the old template matched fail; a replacement of another name or
// kind is an error; a specialization cannot be replaced; a decorator that
// throws is reported at the decorator.

#include <meta>

using namespace std::meta;

struct no_match { };
consteval decorator_result unusable(info f) {
  return replace(^^{ void \(id(identifier_of(f)))(no_match); });
}

// The only candidate left does not take an int.
@unusable template <class T> T only(T x) { return x; }	// expected-error {{the tokens of 'replace' must begin with a declaration of 'only' of the same kind}}
int a = only(1);                                // expected-error {{could not convert '1' from 'int' to 'no_match'}}

// Address of a specialization of a replacement with another type.
consteval decorator_result by_ref(info f) {
  return replace(^^{
    template <class T> T \(id(identifier_of(f)))(const T& x) { return x; }
  });
}
@by_ref template <class T> T ident(T x) { return x; }
int ok = ident(2);
int (*p)(int) = &ident<int>;                    // expected-error {{no matches converting function}}
template long ident<long>(long);                // expected-error {{does not match any template declaration}}

// A variable template replaced by a function: another kind.
consteval decorator_result to_function(info v) {
  return replace(^^{ int \(id(identifier_of(v)))(); });
}
@to_function template <class T> constexpr T value = T();	// expected-error {{the tokens of 'replace' must begin with a declaration of 'value' of the same kind}}

// The replacement declares another name.
consteval decorator_result other_name(info f) {
  return replace(^^{ int unrelated(int); });
}
@other_name template <class T> T named(T x) { return x; }	// expected-error {{the tokens of 'replace' must begin with a declaration of 'named' of the same kind}}
int c = named(1);                               // expected-error {{'named' was not declared in this scope}}

// A decorator before the template-head gets the template itself:
// return_type_of throws for a template.
consteval decorator_result ret(info f) {
  (void) return_type_of(f);
  return keep();
}
@ret template <class T> T whole(T x) { return x; }   // expected-error {{uncaught exception}}

// After the template-head the decorators run on each specialization when
// it is first used: a specialization of a function template cannot be
// replaced (only its body can change).
consteval decorator_result drop(info f) {
  return replace(^^{ int spec(int); });
}
template <class T>
@drop T spec(T x) { return x; }			// expected-error {{'replace' does not apply to 'T spec(T) [with T = int]', a specialization of a function template: at its instantiation only its body can change ('set_body')}}
int d = spec(1);

// A decorator metafunction that throws: reported at the decorator.
consteval void refuse_fin(info) { throw "refused"; }
consteval decorator_result refuse(info) { return on_finalize(^^refuse_fin); }
@refuse int refused_variable = 1;               // expected-error {{uncaught exception}}
// dg2lit: was { dg-prune-output "in token sequence injected here" }
// dg2lit: was { dg-prune-output "was removed here" }
