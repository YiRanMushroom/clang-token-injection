// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fproc-macro -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fproc-macro -fexperimental-new-constant-interpreter -fsyntax-only -verify -fti-splice-stress %s

// A macro call reached first by a tentative analysis (Sema's SFINAE trap) is
// evaluated there, once, and its expansion stays: its errors are reported
// exactly once, not trapped (GCC reports them too). The default-argument comma
// heuristic scans `name!() b = 2` as a parameter declaration under
// Sema::TentativeAnalysisScope, and the declaration-specifier scanner is a
// splice site.

#include <meta>

using seq = std::meta::token_sequence;

template <int, int> struct X { static constexpr int v = 0; };

consteval seq ty(seq, seq) { return ^^{ int }; } consteval ty!(...) = ty;
consteval seq bad(seq, seq) {
  int *p = nullptr;
  *p = 1; // expected-note {{dereferencing a null pointer}}
  return ^^{ int };
} consteval bad!(...) = bad;

struct S {
  // The comma ends the default argument here (`int b = 2>::v` is a parameter
  // declaration), so X<1 lacks its '>'.
  void f(int a = X<1, ty!() b = 2>::v); // expected-error {{expected '>'}} \
                                        // expected-note {{to match this '<'}} \
                                        // expected-error {{no member named 'v' in the global namespace}}
  void g(int a = X<1, bad!() b = 2>::v); // expected-error {{expansion of macro 'bad!' is not a constant expression}} \
                                         // expected-note {{in call to}}
  void h(int a = X<1, nosuch!() b = 2>::v); // expected-error {{there is no macro 'nosuch!'}}
};
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fproc-macro -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fproc-macro -fexperimental-new-constant-interpreter -fsyntax-only -verify -fti-splice-stress %s
