// The C interface of native macro libraries (token_injection_native.h) in C++:
// the same layout as in C, std::meta::native_result's layout for tin_result,
// and TIN_EXPORT on functions with C and with C++ linkage.

// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -std=c++17 -pedantic -Wall -Wextra -Werror -fsyntax-only -verify %s
// RUN: %clang_cc1 -triple i386-unknown-linux-gnu -std=c++17 -pedantic -Wall -Wextra -Werror -fsyntax-only -verify %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++17 -pedantic -Wall -Wextra -Werror -fsyntax-only -verify %s
// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -std=c++26 -freflection -pedantic -Wall -Wextra -Werror -fsyntax-only -verify %s

// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -std=c++17 -fvisibility=hidden -emit-llvm -o - %s | FileCheck %s --check-prefix=ELF
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++17 -emit-llvm -o - %s | FileCheck %s --check-prefix=WIN

// RUN: rm -rf %t
// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -std=c++17 -fmodules -fimplicit-module-maps -fmodules-cache-path=%t -fsyntax-only -verify %s

// expected-no-diagnostics

#include <stddef.h>
#include <token_injection_native.h>

static_assert(TIN_API_VERSION == 3, "");
static_assert(TIN_VALUE_LIST == 9, "");
static_assert(sizeof(tin_handle) == 4, "");
static_assert(sizeof(tin_value) == 16 && offsetof(tin_value, v) == 8, "");
static_assert(offsetof(tin_api, invoke) == 2 * 4 + 27 * sizeof(void *), "");
static_assert(offsetof(tin_api, invoke_info) ==
                  offsetof(tin_api, depend_on_file) + sizeof(void *), "");
static_assert(offsetof(tin_api, seq_append_value) ==
                  offsetof(tin_api, invoke_info) + 6 * sizeof(void *), "");
static_assert(sizeof(tin_api) == 8 + 43 * sizeof(void *), "");

// tin_result has the layout of std::meta::native_result, which is
// struct { bool ok; const char *text; }.
struct native_result_layout {
  bool ok;
  const char *text;
};
static_assert(sizeof(tin_result) == sizeof(native_result_layout), "");
static_assert(offsetof(tin_result, text) ==
                  offsetof(native_result_layout, text), "");
static_assert(__is_same(decltype(tin_result::ok), bool), "");

// The text interface and the structured interface, C linkage.
extern "C" TIN_EXPORT tin_result text_macro(const char *) {
  return {true, "int x;"};
}

extern "C" TIN_EXPORT tin_result c_macro(const tin_api *api, tin_seq args,
                                         tin_seq *result) {
  *result = args;
  return {api->version >= 1, nullptr};
}

// C++ linkage: the compiler looks up the mangled name.
namespace ns {
TIN_EXPORT tin_result cxx_macro(const tin_api *, tin_seq args,
                                tin_seq *result) {
  *result = args;
  return {true, nullptr};
}
} // namespace ns

static_assert(__is_same(decltype(c_macro), tin_native_fn), "");
static_assert(__is_same(decltype(ns::cxx_macro), tin_native_fn), "");

// ELF-NOT: define hidden
// ELF-DAG: define {{.*}}@text_macro(
// ELF-DAG: define {{.*}}@c_macro(
// ELF-DAG: define {{.*}}@_ZN2ns9cxx_macroEPK7tin_apijPj(

// WIN-DAG: define dso_local dllexport {{.*}}@text_macro(
// WIN-DAG: define dso_local dllexport {{.*}}@c_macro(
// WIN-DAG: define dso_local dllexport {{.*}}@"?cxx_macro@ns@@{{.*}}"(
