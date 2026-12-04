// -fnative-source= (NAT-SOURCE, the GCC implementation's native build
// cache): the compiler compiles the native sources with its own driver and
// links them into the native library of the translation unit at the first
// native_call, then loads it like -fnative-macro-lib=. The cache has the
// layout of contrib/token-injection/NATIVE-CACHE.md: one manifest per source
// key whose line lists the object key and each included header with its
// content hash, one object per source, one library, no lock or temporary
// file left.

// REQUIRES: system-linux, cxx-stdlib
// RUN: rm -rf %t && split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection \
// RUN:   -fnative-source=%t/answer.cpp -fnative-source=%t/echo.cpp \
// RUN:   -fnative-source-options=-nostdlib -fnative-cache=%t/cache \
// RUN:   -fnative-jobs=2 -fsyntax-only -Xclang -verify %t/main.cpp
// RUN: ls %t/cache/manifest | count 2
// RUN: ls %t/cache/obj | count 2
// RUN: ls %t/cache/lib | count 1
// RUN: ls %t/cache/lock | count 0
// RUN: ls %t/cache/tmp | count 0
// RUN: cat %t/cache/manifest/* | FileCheck %s
// CHECK: {{^[0-9a-f]+}}{{.+}}gtl/native.h{{.}}{{[0-9a-f]+}}
// CHECK: {{^[0-9a-f]+}}{{.+}}gtl/native.h{{.}}{{[0-9a-f]+}}

//--- answer.cpp
#include <gtl/native.h>

extern "C" TIN_EXPORT tin_result answer(const char *) { return {true, "42"}; }

//--- echo.cpp
#include <gtl/native.h>

extern "C" TIN_EXPORT tin_result echo(const char *Arg) { return {true, Arg}; }

//--- main.cpp
// expected-no-diagnostics
#include <meta>

using std::meta::native_call;
using std::meta::native_result;

extern "C" native_result answer(const char *);
extern "C" native_result echo(const char *);

static_assert(native_call(^^answer, ^^{ x }) == ^^{ 42 });
static_assert(native_call(^^echo, ^^{ a + b }) == ^^{ a + b });
