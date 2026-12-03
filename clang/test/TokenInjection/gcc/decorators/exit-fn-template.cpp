// Converted from gcc/testsuite/g++.dg/decorators/exit-fn-template.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections %s -o %t
// RUN: %t | FileCheck %s
// X2 decorators round 2 exit (ported to set_body, open-entity) — template
// <class T> @logged T twice(T): the decorator runs on each specialization
// when it is first used (decorator after the template-head) and wraps its
// body, which logs the call; the template parameter name is bound in the
// written body

#include <meta>
#include <string_view>
#include <cstdio>

using namespace std::meta;

// The name of a function or of the template a specialization comes from
// (P2996: a specialization has template arguments, hence no identifier).
consteval std::string_view name_of(info f) {
  return has_template_arguments(f) ? identifier_of(template_of(f)) : identifier_of(f);
}

consteval decorator_result logged(info f) {
  auto ty = display_string_of(type_of(parameters_of(f)[0]));
  auto old = body_tokens_of(function_body_of(f));
  set_body(f, ^^{ {
    std::printf("call %s with %s\n", \(str_lit(name_of(f))), \(str_lit(ty)));
    \tokens(old)
  } });
  return keep();
}

int calls = 0;

template <class T>
@logged T twice(T x) {
  T r = x + x;          // the template parameter name is bound
  ++calls;
  return r;
}

int main() {
  if (twice(21) != 42) __builtin_abort();
  if (twice(1.25) != 2.5) __builtin_abort();
  if (twice(4) != 8) __builtin_abort();          // the int specialization again: decorated once
  if (twice<long>(3) != 6L) __builtin_abort();
  if (calls != 4) __builtin_abort();
  // The address of a specialization; an explicit instantiation.
  int (*p)(int) = &twice<int>;
  if (p(5) != 10 or calls != 5) __builtin_abort();
}
template short twice<short>(short);
// dg2lit: dg-output, see the CHECK lines at the end
// dg2lit: dg-output, see the CHECK lines at the end
// dg2lit: dg-output, see the CHECK lines at the end
// dg2lit: dg-output, see the CHECK lines at the end
// dg2lit: dg-output, see the CHECK lines at the end

// dg-output of the original test:
// CHECK: call twice with int{{.*}}
call twice with double{{.*}}
call twice with int{{.*}}
call twice with long int{{.*}}
call twice with int
