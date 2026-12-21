// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && mkdir -p %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -fconsteval-profile=%t/p.txt -fconsteval-profile-limit=0 %s
// RUN: FileCheck %s --input-file=%t/p.txt
//
// -fsyntax-only: the source's name in the current directory.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -fconsteval-profile -fconsteval-profile-limit=1 %s
// RUN: FileCheck %s --check-prefix=LIMIT --input-file=%t/consteval-profile.cpp.consteval-profile.txt
//
// Otherwise next to the output.
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -c -o %t/x.o -fconsteval-profile %s
// RUN: FileCheck %s --check-prefix=LIMIT0 --input-file=%t/x.o.consteval-profile.txt
//
// RUN: %clang -### -fconsteval-profile -fconsteval-profile-limit=3 -fsyntax-only %s 2>&1 | FileCheck %s --check-prefix=DRIVER
// DRIVER: "-fconsteval-profile" "-fconsteval-profile-limit=3"

// recon/spec/behavior.md chapter 19: the constant-evaluation profiler.

#include <meta>

constexpr int fib(int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
constexpr int sq(int n) { return n * n; }
consteval int twice(int n) { return 2 * sq(n); }
constexpr unsigned len(const char *s) { return __builtin_strlen(s); }

template <int N> struct A { static constexpr int value = N; };

constexpr int x = fib(15);
static_assert(fib(10) == 55);
A<fib(5)> a;
int use() { return twice(3); }
consteval {
  std::meta::queue_injection(^^{ constexpr int z = 1; });
}
constexpr unsigned l = len("abc");

// The evaluations first, by steps, each with the functions with the most self
// steps in it.
// CHECK:      Constant evaluation profile of {{.*}}consteval-profile.cpp
// CHECK-NEXT: steps: {{[0-9]+}}, evaluations: {{[0-9]+}}, evaluation time: {{[0-9]+\.[0-9][0-9][0-9]}} ms, parsing injected code: {{[0-9]+\.[0-9][0-9][0-9]}} ms
// CHECK-EMPTY:
// CHECK-NEXT: Evaluations, by steps ({{[0-9]+}})
// CHECK-NEXT: {{^ *}}steps{{ +}}ms{{ +}}parse ms  evaluation{{ +}}location
// CHECK-NEXT: {{^ *[0-9]+ +[0-9.]+ +[0-9.]+}}  initializer of x{{ +}}{{.*}}consteval-profile.cpp:28:15
// CHECK-NEXT: {{^ +}}top: fib {{[0-9]+$}}
// CHECK:      {{^ *[0-9]+ +[0-9.]+ +[0-9.]+}}  static_assert{{ +}}{{.*}}consteval-profile.cpp:29:15
// CHECK-NEXT: {{^ +}}top: fib {{[0-9]+$}}
// The condition is evaluated once (no folding of its comparison for a
// warning).
// CHECK-NOT:  folding{{ +}}{{.*}}consteval-profile.cpp:29:15
// CHECK:      {{^ *[0-9]+ +[0-9.]+ +[0-9.]+}}  template argument{{ +}}{{.*}}consteval-profile.cpp:30:3
// CHECK-NEXT: {{^ +}}top: fib {{[0-9]+$}}
// The parse of what the block injected is its parse time.
// CHECK:      {{^ *[0-9]+ +[0-9.]+ +[0-9]+\.[0-9]*[1-9][0-9]*}}  consteval block{{ +}}{{.*}}consteval-profile.cpp:32:1
// CHECK:      {{^ *[0-9]+ +[0-9.]+ +[0-9.]+}}  consteval call twice{{ +}}{{.*}}consteval-profile.cpp:31:20
// CHECK-NEXT: {{^ +}}top: twice 6; sq 4{{$}}
// CHECK:      {{^ *[0-9]+ +[0-9.]+ +[0-9.]+}}  initializer of l{{ +}}{{.*}}consteval-profile.cpp:35:20
// CHECK:      {{^ *[0-9]+ +[0-9.]+ +[0-9.]+}}  initializer of z{{ +}}{{.*}}consteval-profile.cpp:32:1
//
// Then the functions, by self steps.
// CHECK:      Functions, by self steps ({{[0-9]+}})
// CHECK-NEXT: {{^ *}}calls  self steps  total steps  self ms  total ms  function{{ +}}location
// CHECK-NEXT: {{^ *[0-9]+ +[0-9]+ +[0-9]+ +[0-9.]+ +[0-9.]+}}  fib{{ +}}{{.*}}consteval-profile.cpp:21:15
// CHECK-DAG:  {{^ *}}1{{ +}}6{{ +}}10{{ +[0-9.]+ +[0-9.]+}}  twice{{ +}}{{.*}}consteval-profile.cpp:23:15
// CHECK-DAG:  {{^ *}}1{{ +}}4{{ +}}4{{ +[0-9.]+ +[0-9.]+}}  sq{{ +}}{{.*}}consteval-profile.cpp:22:15
//
// Builtins (the reflection functions among them) are entries of their own.
// CHECK:      Built-in and native calls, by time ({{[0-9]+}})
// CHECK-NEXT: {{^ *}}calls  self ms  total ms  kind{{ +}}function{{ +}}location
// CHECK-DAG:  {{^ *[0-9]+ +[0-9.]+ +[0-9.]+}}  builtin  __builtin_strlen{{ +}}-
// CHECK-DAG:  {{^ *[0-9]+ +[0-9.]+ +[0-9.]+}}  builtin  __builtin_ti_inject{{ +}}-

// Each table is cut at -fconsteval-profile-limit= lines.
// LIMIT:      Evaluations, by steps ({{[0-9]+}}, 1 shown)
// LIMIT-NEXT: {{^ *}}steps
// LIMIT-NEXT: initializer of x
// LIMIT-NEXT: top: fib
// LIMIT-NEXT: ... {{[0-9]+}} more (-fconsteval-profile-limit=0 shows all)
// LIMIT-EMPTY:
// LIMIT-NEXT: Functions, by self steps ({{[0-9]+}}, 1 shown)
// LIMIT-NEXT: {{^ *}}calls
// LIMIT-NEXT: fib
// LIMIT-NEXT: ... {{[0-9]+}} more

// LIMIT0: Evaluations, by steps
// LIMIT0: initializer of x
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && mkdir -p %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -fconsteval-profile=%t/p.txt -fconsteval-profile-limit=0 %s
// RUN: FileCheck %s --input-file=%t/p.txt
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -fconsteval-profile -fconsteval-profile-limit=1 %s
// RUN: FileCheck %s --check-prefix=LIMIT --input-file=%t/consteval-profile.cpp.consteval-profile.txt
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -c -o %t/x.o -fconsteval-profile %s
// RUN: FileCheck %s --check-prefix=LIMIT0 --input-file=%t/x.o.consteval-profile.txt
// RUN: %clang -### -fconsteval-profile -fconsteval-profile-limit=3 -fsyntax-only %s 2>&1 | FileCheck %s --check-prefix=DRIVER
