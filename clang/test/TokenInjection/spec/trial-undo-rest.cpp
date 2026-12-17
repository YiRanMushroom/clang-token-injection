// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection \
// RUN:   -fsyntax-only -Xclang -verify -MD -MF main.d main.cpp
// RUN: FileCheck %s --check-prefix=DEP < main.d
//
// Spec 2.7: is_well_formed changes nothing, except the template
// instantiations it causes. A depends_on that runs in the trial's tokens does
// not reach the dependency output, and __COUNTER__ taken in the trial (here
// by a macro that preprocesses it) is given back. Outside a trial both stay.
//
// DEP: kept.txt
// DEP-NOT: trial.txt

//--- kept.txt
//--- trial.txt
//--- main.cpp
// expected-no-diagnostics
#include <meta>
using namespace std::meta;
using seq = token_sequence;

@std::meta::macro
consteval seq cnt(seq, seq) {
  auto user = current_preprocessor_context();
  return preprocess({}, translation_unit_of(user), evaluation_place_of(user),
                    tokenize("__COUNTER__"));
}

constexpr int base = __COUNTER__;
consteval {
  if (!is_well_formed(^^{
        consteval { std::meta::depends_on("trial.txt"); }
        constexpr int in_trial = cnt!();
      }))
    throw "the trial failed";
}
static_assert(__COUNTER__ == base + 1);   // the trial's value is given back

consteval { std::meta::depends_on("kept.txt"); }
constexpr int outside = cnt!();
static_assert(outside == base + 2 && __COUNTER__ == base + 3);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support \
// RUN:   -fsyntax-only -Xclang -verify -MD -MF main.d main.cpp
// RUN: FileCheck %s --check-prefix=DEP < main.d
