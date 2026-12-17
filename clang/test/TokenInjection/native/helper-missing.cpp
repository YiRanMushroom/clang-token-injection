// -fnative-calls=isolated without clang-native-helper next to the compiler:
// an error naming the missing file, once. With -fnative-helper-optional
// (clangd's default mode) no call runs and a remark says why. A library that
// cannot be loaded gives the same error in the helper as in this process.

// REQUIRES: cxx-stdlib
// UNSUPPORTED: system-windows
// RUN: rm -rf %t && mkdir -p %t/bin && cd %t
// A compiler without the helper next to it:
// RUN: ln -L %clang %t/bin/clang || cp -L %clang %t/bin/clang
// RUN: %t/bin/clang -resource-dir=%resource_dir/.. %{cxx-stdlib} -std=c++26 \
// RUN:   -freflection -ftoken-injection -fdecorators -fnative-calls=isolated \
// RUN:   -fnative-macro-lib=./does-not-exist.so -fsyntax-only \
// RUN:   -Xclang -verify=missing -Xclang -verify-ignore-unexpected=note %s
// RUN: not %t/bin/clang -resource-dir=%resource_dir/.. %{cxx-stdlib} -std=c++26 \
// RUN:   -freflection -ftoken-injection -fdecorators -fnative-calls=isolated \
// RUN:   -fnative-macro-lib=./does-not-exist.so -fsyntax-only %s 2>&1 \
// RUN:   | FileCheck --check-prefix=PATH -DDIR=%t %s
// PATH: error: -fnative-calls=isolated runs native calls in the helper process '[[DIR]]/bin/clang-native-helper', which is not there
// PATH-NOT: which is not there
// RUN: %t/bin/clang -resource-dir=%resource_dir/.. %{cxx-stdlib} -std=c++26 \
// RUN:   -freflection -ftoken-injection -fdecorators -fnative-calls=isolated \
// RUN:   -Xclang -fnative-helper-optional -Rnative-calls \
// RUN:   -fnative-macro-lib=./does-not-exist.so -fsyntax-only \
// RUN:   -Xclang -verify=optional -Xclang -verify-ignore-unexpected=note %s
//
// Loading: the same error, in this process and in the helper.
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection \
// RUN:   -fdecorators -fnative-macro-lib=./does-not-exist.so -fsyntax-only %s \
// RUN:   2>&1 | grep "cannot load" > in-process.txt
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection \
// RUN:   -fdecorators -fnative-calls=isolated \
// RUN:   -fnative-macro-lib=./does-not-exist.so -fsyntax-only %s \
// RUN:   2>&1 | grep "cannot load" > isolated.txt
// RUN: FileCheck --check-prefix=LOAD --input-file=in-process.txt %s
// RUN: diff in-process.txt isolated.txt
// LOAD: error: cannot load the native library './does-not-exist.so':

#include <meta>

consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}
@nc consteval long twice(int);

// missing-error@+3 {{runs native calls in the helper process}}
// optional-remark@+2 {{native calls are not run here (-fnative-calls=isolated: the helper process for them, clang-native-helper, is not next to this program); what depends on their results is left out}}
// missing-error@+1 {{static assertion expression is not an integral constant expression}} optional-error@+1 {{static assertion expression is not an integral constant expression}}
static_assert(twice(2) == 4);
static_assert(twice(3) == 6); // missing-error {{static assertion}} optional-error {{static assertion}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && mkdir -p %t/bin && cd %t
// RUN: ln -L %clang %t/bin/clang || cp -L %clang %t/bin/clang
// RUN: %t/bin/clang -resource-dir=%resource_dir/.. %{cxx-stdlib} -std=c++26 \
// RUN:   -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fnative-calls=isolated \
// RUN:   -fnative-macro-lib=./does-not-exist.so -fsyntax-only \
// RUN:   -Xclang -verify=missing -Xclang -verify-ignore-unexpected=note %s
// RUN: not %t/bin/clang -resource-dir=%resource_dir/.. %{cxx-stdlib} -std=c++26 \
// RUN:   -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fnative-calls=isolated \
// RUN:   -fnative-macro-lib=./does-not-exist.so -fsyntax-only %s 2>&1 \
// RUN:   | FileCheck --check-prefix=PATH -DDIR=%t %s
// RUN: %t/bin/clang -resource-dir=%resource_dir/.. %{cxx-stdlib} -std=c++26 \
// RUN:   -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fnative-calls=isolated \
// RUN:   -Xclang -fnative-helper-optional -Rnative-calls \
// RUN:   -fnative-macro-lib=./does-not-exist.so -fsyntax-only \
// RUN:   -Xclang -verify=optional -Xclang -verify-ignore-unexpected=note %s
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support \
// RUN:   -fdecorators -fnative-macro-lib=./does-not-exist.so -fsyntax-only %s \
// RUN:   2>&1 | grep "cannot load" > in-process.txt
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support \
// RUN:   -fdecorators -fnative-calls=isolated \
// RUN:   -fnative-macro-lib=./does-not-exist.so -fsyntax-only %s \
// RUN:   2>&1 | grep "cannot load" > isolated.txt
// RUN: FileCheck --check-prefix=LOAD --input-file=in-process.txt %s
// RUN: diff in-process.txt isolated.txt
