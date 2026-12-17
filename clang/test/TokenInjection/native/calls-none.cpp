// -fnative-calls=none (tools such as clangd; the user ruling on native calls
// in the editor): a native call is not run. The evaluation that needs it
// fails; a remark (-Rnative-calls, which clangd passes) says once why.
// isolated runs the calls in a separate process: isolated.cpp.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-macro-lib=./does-not-exist.so -fnative-calls=none -Rnative-calls \
// RUN:   -fsyntax-only -Xclang -verify=none -Xclang -verify-ignore-unexpected=note %s
// Only one remark:
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-macro-lib=./does-not-exist.so -fnative-calls=none -Rnative-calls \
// RUN:   -fsyntax-only %s 2>&1 | grep "are not run here" | count 1
// RUN: not %clang -fnative-calls=other -fsyntax-only -x c++ /dev/null 2>&1 | FileCheck --check-prefix=BAD %s
// BAD: invalid value 'other' in '-fnative-calls=other'

#include <meta>

consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}
@nc consteval long twice(int);

// none-remark@+2 {{native calls are not run here (-fnative-calls=none); what depends on their results is left out}}
// none-error@+1 {{static assertion expression is not an integral constant expression}}
static_assert(twice(2) == 4);
static_assert(twice(3) == 6); // none-error {{static assertion}}
// none-note@*:* 2 {{the native call of 'twice' failed}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-macro-lib=./does-not-exist.so -fnative-calls=none -Rnative-calls \
// RUN:   -fsyntax-only -Xclang -verify=none -Xclang -verify-ignore-unexpected=note %s
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-macro-lib=./does-not-exist.so -fnative-calls=none -Rnative-calls \
// RUN:   -fsyntax-only %s 2>&1 | grep "are not run here" | count 1
// RUN: not %clang -fnative-calls=other -fsyntax-only -x c++ /dev/null 2>&1 | FileCheck --check-prefix=BAD %s
