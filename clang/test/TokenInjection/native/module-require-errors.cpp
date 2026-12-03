// A native macro library that an imported module requires and that is not
// found (the directories searched end with the module file's), or that is
// found but cannot be loaded, is diagnosed at the import (the texts of the
// GCC implementation). The interface itself does not search its output
// directory.

// REQUIRES: system-linux
// RUN: rm -rf %t && split-file %s %t && mkdir %t/lib %t/pcm %t/empty
// RUN: %clang -shared -fPIC -nostdlib -o %t/lib/libtst.so %t/tst.c
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter \
// RUN:   -fnative-macro-path=%t/lib -emit-module-interface %t/m.cppm -o %t/pcm/m.pcm

// Not found: searched -fnative-macro-path=, then the module file's directory.
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -fnative-macro-path=%t/empty -fprebuilt-module-path=%t/pcm -verify=missing %t/use.cpp
// Without -fnative-macro-path= (and without -fnative-call, which the importer
// does not need), the module file's directory is still searched.
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -fprebuilt-module-path=%t/pcm -verify=missing-nodirs %t/use.cpp

// Found in the module file's directory but not a library.
// RUN: echo "not a shared library" > %t/pcm/libtst.so
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -fprebuilt-module-path=%t/pcm -verify=bad %t/use.cpp

// The interface searches only -fnative-macro-path= (not %t/pcm, where a file
// of that name now is).
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter \
// RUN:   -fnative-macro-path=%t/empty -emit-module-interface %t/m.cppm -o %t/pcm/m2.pcm -verify=iface

//--- tst.c
#include <token_injection_native.h>

TIN_EXPORT tin_result upper(const char *S) {
  tin_result R = {1, S};
  return R;
}

//--- m.cppm
module;
#include <token_injection_native.h>
export module m;
static_assert(__builtin_ti_test_native_require("tst") == 1);
// iface-error@-1 {{native macro library 'tst' ('libtst.so') not found}}
// iface-note-re@-2 {{searched: {{.*}}empty{{$}}}}
export extern "C" tin_result upper(const char *);

//--- use.cpp
import m;
// missing-error@-1 {{module 'm' requires the native macro library 'tst' ('libtst.so'), which was not found}}
// missing-note-re@-2 {{searched: {{.*}}empty, {{.*}}pcm{{$}}}}
// missing-nodirs-error@-3 {{module 'm' requires the native macro library 'tst' ('libtst.so'), which was not found}}
// missing-nodirs-note-re@-4 {{searched: {{.*}}pcm{{$}}}}
// bad-error-re@-5 {{cannot load native macro library: {{.*}}libtst.so: {{.+}}}}
// bad-note@-6 {{the library is required by module 'm'}}
