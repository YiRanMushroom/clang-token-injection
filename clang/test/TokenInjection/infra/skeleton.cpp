// The test-only builtins exist with -fti-test-hooks and only then; the hook
// layer does not change anything else with -ftoken-injection.

// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fsyntax-only -verify=hooks %s
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fno-spell-checking -fsyntax-only -verify=nohooks %s
// RUN: %clang_cc1 -std=c++26 -fno-spell-checking -fsyntax-only -verify=nohooks %s

// hooks-no-diagnostics

#if __has_builtin(__builtin_ti_test_count)
static_assert(__has_builtin(__builtin_ti_test_add_member));
static_assert(__has_builtin(__builtin_ti_test_member_count));

struct S { int a; };

int f(int k) {
  return __builtin_ti_test_count(k) + __builtin_ti_test_member_count((S *)0) +
         __builtin_ti_test_add_member((S *)0, "int b;");
}
#else
static_assert(!__has_builtin(__builtin_ti_test_add_member));
static_assert(!__has_builtin(__builtin_ti_test_member_count));

int f(int k) {
  return __builtin_ti_test_count(k); // nohooks-error {{use of undeclared identifier '__builtin_ti_test_count'}}
}
#endif
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fsyntax-only -verify=hooks %s
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fexperimental-macro-support -fno-spell-checking -fsyntax-only -verify=nohooks %s
// RUN: %clang_cc1 -std=c++26 -fno-spell-checking -fsyntax-only -verify=nohooks %s
