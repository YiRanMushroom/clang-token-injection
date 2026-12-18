// recon/spec/behavior.md 7.5, example 2: a decorated friend declaration: the decorator receives the
// function or the class the friend declaration declares.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <meta>
using namespace std::meta;

// `same` (not shown in the example) marks the entity it receives.
consteval decorator_result same(info target) { annotate(target, reflect_constant(1)); return keep(); }
struct Y { };

struct HF {
  int v;
  @same friend constexpr int twice(HF h) { return 2 * h.v; }   // receives ^^twice
  @same friend int other(HF);                                  // receives ^^other
  @same friend class X;                                        // as  @same class X;
  @same friend Y;                                              // expected-error {{a friend declaration without a class-key cannot be decorated}}
};

// Declared again at namespace scope so that they can be named.
constexpr int twice(HF h);
int other(HF);
class X;
static_assert(annotations_of(^^twice).size() == 1);
static_assert(annotations_of(^^other).size() == 1);
static_assert(annotations_of(^^X).size() == 1);
static_assert(annotations_of(^^HF).size() == 0);
static_assert(twice(HF{2}) == 4);
