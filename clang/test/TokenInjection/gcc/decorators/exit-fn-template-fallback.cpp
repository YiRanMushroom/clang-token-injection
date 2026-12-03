// Converted from gcc/testsuite/g++.dg/decorators/exit-fn-template-fallback.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// REQUIRES: token-injection-open-entity
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t | FileCheck %s
// X2 decorators round 2 exit — a decorator that makes a specialization unusable for a call: overload resolution with the templates as written selects it, its transformed form does not accept the arguments, the candidate is discarded and another overload is chosen

#include <meta>
#include <string_view>
#include <cstdio>

using seq = std::meta::token_sequence;

struct no_match { };

// Integral specializations stay as written; others become a function that
// accepts nothing a caller has.
// The name of a function or of the template a specialization comes from
// (P2996: a specialization has template arguments, hence no identifier).
consteval std::string_view name_of(std::meta::info f) {
  return has_template_arguments(f) ? identifier_of(template_of(f)) : identifier_of(f);
}

consteval seq integral_only(std::meta::info f) {
  if (is_integral_type(type_of(parameters_of(f)[0])))
    return declaration_tokens_of(f);
  return ^^{ void \(std::meta::id(name_of(f)))(no_match); };
}

template <class T>
@integral_only T half(T x) { return x / 2; }

// Worse than the template for float, chosen when the template's candidate
// is discarded.
long double half(long double x) { return x * 0.5L; }

int main() {
  int i = half(7);                 // template, transformed: as written
  long double f = half(3.0f);      // template half<float> discarded -> half(long double)
  std::printf("half(7) = %d, half(3.0f) = %.2Lf\n", i, f);
  if (i != 3 or f != 1.5L) __builtin_abort();
}
// dg2lit: dg-output, see the CHECK lines at the end

// dg-output of the original test:
// CHECK: half(7) = 3, half(3{{.}}0f) = 1{{.}}50
