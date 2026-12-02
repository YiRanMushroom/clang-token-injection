// The C interface of native macro libraries (token_injection_native.h): plain
// C99 and C11, the same layout on every host (checked against the GCC
// implementation's layout checks), and TIN_EXPORT exporting a native
// function from an ELF shared object and from a Windows DLL.

// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -std=c99 -pedantic -Wall -Wextra -Werror -fsyntax-only -verify %s
// RUN: %clang_cc1 -triple i386-unknown-linux-gnu -std=c99 -pedantic -Wall -Wextra -Werror -fsyntax-only -verify %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c99 -pedantic -Wall -Wextra -Werror -fsyntax-only -verify %s
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -std=c11 -pedantic -Wall -Wextra -Werror -fsyntax-only -verify %s
// RUN: %clang_cc1 -triple x86_64-w64-windows-gnu -std=c11 -pedantic -Wall -Wextra -Werror -fsyntax-only -verify %s
// RUN: %clang_cc1 -triple aarch64-apple-darwin -std=c11 -pedantic -Wall -Wextra -Werror -fsyntax-only -verify %s

// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -std=c99 -fvisibility=hidden -emit-llvm -o - %s | FileCheck %s --check-prefix=ELF
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c99 -emit-llvm -o - %s | FileCheck %s --check-prefix=WIN
// RUN: %clang_cc1 -triple x86_64-w64-windows-gnu -std=c99 -emit-llvm -o - %s | FileCheck %s --check-prefix=WIN

// RUN: rm -rf %t
// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -std=c99 -fmodules -fimplicit-module-maps -fmodules-cache-path=%t -fsyntax-only -verify %s

// expected-no-diagnostics

#include <stddef.h>
#include <token_injection_native.h>

/* C99 has no _Static_assert.  */
#define CHECK(name, cond) typedef char check_##name[(cond) ? 1 : -1]

#define PTR sizeof(void *)

CHECK(version, TIN_API_VERSION == 3);
CHECK(handle, sizeof(tin_handle) == 4);
CHECK(value_list, TIN_VALUE_LIST == 9);
CHECK(value_access, TIN_VALUE_ACCESS == 8 && TIN_ACCESS_CURRENT == 2);
CHECK(token_kinds, TIN_TOKEN_IDENTIFIER == 0 && TIN_TOKEN_UNKNOWN == 5);

CHECK(result, sizeof(tin_result) == 2 * PTR);
CHECK(result_text, offsetof(tin_result, text) == PTR);
CHECK(value, sizeof(tin_value) == 16 && offsetof(tin_value, v) == 8);

/* The table: version and size first, then 27 members of version 1, 9 of
   version 2 and 7 of version 3, in this order, never moved.  */
CHECK(api_version, offsetof(tin_api, version) == 0);
CHECK(api_size_member, offsetof(tin_api, size) == 4);
CHECK(api_first, offsetof(tin_api, seq_size) == 8);
CHECK(api_v1_last, offsetof(tin_api, last_error) == 8 + 26 * PTR);
CHECK(api_invoke, offsetof(tin_api, invoke) == 2 * 4 + 27 * PTR);
CHECK(api_invoke_info,
      offsetof(tin_api, invoke_info) == offsetof(tin_api, depend_on_file) + PTR);
CHECK(api_v2_last, offsetof(tin_api, depend_on_file) == 8 + 35 * PTR);
CHECK(api_seq_append_value,
      offsetof(tin_api, seq_append_value) == offsetof(tin_api, invoke_info) + 6 * PTR);
CHECK(api_size, sizeof(tin_api) == 8 + 43 * PTR);

TIN_EXPORT tin_result my_macro(const tin_api *api, tin_seq args,
                               tin_seq *result) {
  tin_result r;
  tin_seq out = api->seq_new();
  if (!api->seq_append_seq(out, args) || !api->seq_append_text(out, "+ 1")) {
    r.ok = 0;
    r.text = api->last_error();
    return r;
  }
  *result = out;
  r.ok = 1;
  r.text = NULL;
  return r;
}

tin_native_fn *const as_type = my_macro;

// ELF: define {{(dso_local )?}}{ i8, ptr } @my_macro(
// ELF-NOT: hidden
// WIN: define dso_local dllexport {{.*}}@my_macro(
