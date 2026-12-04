// -fnative-source=: a native source that does not compile is an error of
// this translation unit at the first native_call, with the native compiler's
// diagnostics as a note; later native calls report nothing more (as GCC).

// REQUIRES: system-linux, cxx-stdlib
// RUN: rm -rf %t && split-file %s %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection \
// RUN:   -fnative-source=%t/broken.cpp -fnative-cache=%t/cache -fsyntax-only \
// RUN:   -Xclang -verify %t/main.cpp
// RUN: ls %t/cache/obj | count 0
// RUN: ls %t/cache/lock | count 0

//--- broken.cpp
#include <gtl/native.h>

extern "C" TIN_EXPORT tin_result broken(const char *) {
  return no_such_function_in_native_source();
}

//--- main.cpp
#include <meta>

extern "C" std::meta::native_result broken(const char *);

constexpr auto first = std::meta::native_call(^^broken, ^^{ x });
// expected-error-re@-1 {{the native source '{{.*}}broken.cpp' does not compile}}
// expected-note-re@-2 {{the native compiler said: {{.*}}no_such_function_in_native_source}}
constexpr auto second = std::meta::native_call(^^broken, ^^{ y });
