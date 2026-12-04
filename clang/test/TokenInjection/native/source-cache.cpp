// -fnative-source=: the second compilation finds the object and the library
// in the cache and compiles nothing (-fnative-source-verbose reports it); a
// changed included header is noticed through the manifest and rebuilds; the
// diagnostic format options are passed on but not keyed.

// REQUIRES: system-linux, cxx-stdlib
// RUN: rm -rf %t && split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection \
// RUN:   -fnative-source=%t/lib.cpp -fnative-source-options=-nostdlib \
// RUN:   -fnative-cache=%t/cache -fnative-source-verbose -fsyntax-only \
// RUN:   %t/main.cpp 2>&1 | FileCheck --check-prefix=BUILD %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection \
// RUN:   -fnative-source=%t/lib.cpp -fnative-source-options=-nostdlib \
// RUN:   -fnative-cache=%t/cache -fnative-source-verbose -fsyntax-only \
// RUN:   -fno-color-diagnostics -fmessage-length=0 \
// RUN:   %t/main.cpp 2>&1 | FileCheck --check-prefix=HIT \
// RUN:   --implicit-check-not=compiling --implicit-check-not=linking %s
// RUN: echo "// changed" >> %t/value.h
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection \
// RUN:   -fnative-source=%t/lib.cpp -fnative-source-options=-nostdlib \
// RUN:   -fnative-cache=%t/cache -fnative-source-verbose -fsyntax-only \
// RUN:   %t/main.cpp 2>&1 | FileCheck --check-prefix=BUILD %s
// RUN: ls %t/cache/obj | count 2

// BUILD: remark: native source '{{.*}}lib.cpp': compiling: {{.*}} -std=c++26 {{.*}} -DTOKEN_INJECTION_RUNTIME {{.*}}-nostdlib -c -MD -MF {{.*}}lib.cpp -o {{.*}}.o
// BUILD: remark: native library '{{.*}}.so': linking

// HIT: remark: native source '{{.*}}lib.cpp': found in the cache
// HIT: remark: native library '{{.*}}.so': found in the cache

//--- value.h
#define VALUE "7"

//--- lib.cpp
#include <gtl/native.h>
#include "value.h"

extern "C" TIN_EXPORT tin_result value(const char *) { return {true, VALUE}; }

//--- main.cpp
#include <meta>

extern "C" std::meta::native_result value(const char *);

static_assert(std::meta::native_call(^^value, ^^{ x }) == ^^{ 7 });
