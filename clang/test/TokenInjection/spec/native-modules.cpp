// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection
// DEFINE: %{native} = -Xclang -fgcpp-native-build
// DEFINE: %{nmf} = -Xclang -fnative-import-file=

// recon/spec/behavior.md 4.5: native and target modules, native import,
// __GCPP_NATIVE__ and is_native_module().

// A native-only interface: compiled in the native build; empty in the
// program's build, where nothing after the declaration is preprocessed.
// RUN: %{cc} %{native} --precompile sql.cppm -o sql.n.pcm
// RUN: %{cc} -fsyntax-only sql.cppm -Xclang -verify=empty
// RUN: %{cc} -E sql.cppm | FileCheck sql.cppm
// A global module fragment says the same from the first line.
// RUN: %{cc} -fsyntax-only host.cppm -Xclang -verify=empty
// RUN: %{cc} -E host.cppm | FileCheck host.cppm

// Both versions: one source, compiled twice.
// RUN: %{cc} %{native} --precompile both.cppm -o both.n.pcm -DNATIVE=1
// RUN: %{cc} --precompile both.cppm -o both.t.pcm -DNATIVE=0
// RUN: %{cc} --precompile tgt.cppm -o tgt.t.pcm
// The words in either order mean both versions.
// RUN: %{cc} %{native} --precompile both2.cppm -o both2.n.pcm
// RUN: %{cc} --precompile both2.cppm -o both2.t.pcm
// Precompiling a unit in the build that skips it generates nothing.
// RUN: %{cc} %{native} --precompile tgt.cppm -o tgt.n.pcm
// RUN: test ! -e tgt.n.pcm
// RUN: %{cc} --precompile sql.cppm -o sql.t.pcm
// RUN: test ! -e sql.t.pcm

// native import / import pick the version; `export native import`
// re-exports the native version.
// In the program's build the native version comes from the native module
// builder, here from -fnative-import-file=; in the native build the target
// version from -fmodule-file=. One translation unit may import both.
// RUN: %{cc} -fsyntax-only user.cpp -Xclang -verify %{nmf}sql=sql.n.pcm -fmodule-file=both=both.t.pcm
// RUN: %{cc} -fsyntax-only user-native.cpp -Xclang -verify %{nmf}both=both.n.pcm
// RUN: %{cc} -fsyntax-only user-both.cpp -Xclang -verify %{nmf}both=both.n.pcm -fmodule-file=both=both.t.pcm %{nmf}both2=both2.n.pcm -fmodule-file=both2=both2.t.pcm
// RUN: %{cc} %{native} -fsyntax-only native-unit.cppm -Xclang -verify -fmodule-file=both=both.n.pcm -fmodule-file=tgt=tgt.t.pcm
// RUN: %{cc} -Xclang -ast-dump -fsyntax-only reexport.cppm %{nmf}sql=sql.n.pcm -fmodule-file=tgt=tgt.t.pcm | FileCheck reexport.cppm
// RUN: %{cc} --precompile reexport.cppm -o reexport.pcm %{nmf}sql=sql.n.pcm -fmodule-file=tgt=tgt.t.pcm
// RUN: %{cc} -Xclang -ast-dump-all -fsyntax-only reexport-user.cpp -fmodule-file=reexport=reexport.pcm -fmodule-file=tgt=tgt.t.pcm %{nmf}sql=sql.n.pcm | FileCheck reexport-user.cpp

// Errors.
// RUN: %{cc} -fsyntax-only import-errors.cpp -Xclang -verify %{nmf}sql=sql.n.pcm %{nmf}tgt=tgt.t.pcm
// RUN: %{cc} -fsyntax-only wrong-file.cpp -Xclang -verify -fmodule-file=sql=sql.n.pcm
// RUN: %{cc} %{native} -fsyntax-only impl.cpp -Xclang -verify -fmodule-file=tgt=tgt.t.pcm
// RUN: %{cc} -fsyntax-only impl2.cpp -Xclang -verify -fmodule-file=tgt=tgt.t.pcm
// RUN: %{cc} -fsyntax-only gmf-mismatch.cppm -Xclang -verify
// RUN: %{cc} %{native} -fsyntax-only twice.cppm -Xclang -verify
// RUN: %{cc} --precompile part.cppm -o part.pcm
// RUN: %{cc} -fsyntax-only primary.cppm -Xclang -verify -fmodule-file=pm:part=part.pcm

// Dependency scanning: in the program's build a native unit is empty and
// provides nothing; in the native build it provides its module.
// RUN: clang-scan-deps -format=p1689 -- %{cc} -c sql.cppm -o sql.o | FileCheck scan.txt --check-prefix=TARGET
// RUN: clang-scan-deps -format=p1689 -- %{cc} %{native} -c sql.cppm -o sql.o | FileCheck scan.txt --check-prefix=NATIVE

//--- sql.cppm
// empty-no-diagnostics
export native module sql;
#ifndef __GCPP_NATIVE__
#error the native version only
#endif
export int columns() { return 3; }
// CHECK: export native {{(__preprocessed_)?}}module sql;
// CHECK-NOT: columns

//--- host.cppm
// empty-no-diagnostics
native module;
#include "exists-only-where-the-compiler-runs.h"
export native module host;
// CHECK: native {{(__preprocessed_)?}}module;
// CHECK-NOT: host

//--- both.cppm
native target module;
#include <meta>
export target native module both;
export int f() { return 1; }
static_assert(std::meta::is_native_module() == NATIVE);
#ifdef __GCPP_NATIVE__
static_assert(NATIVE);
export int only_native() { return 2; }
#else
static_assert(!NATIVE);
#endif

//--- tgt.cppm
export target module tgt;
export int g() { return 4; }

//--- both2.cppm
export native target module both2;
export int h() { return 5; }

//--- user.cpp
native import sql;
import both;
int x = columns() + f();
int y = sizeof(&only_native);   // expected-error {{use of undeclared identifier 'only_native'}}

//--- user-both.cpp
// expected-no-diagnostics
import both;
native import both;
import both2;
native import both2;
int x = f() + only_native() + h();

//--- native-unit.cppm
// expected-no-diagnostics
export native module gen;
import tgt;          // the target version, in native code
native import both;  // the native version
int x = g() + only_native();
static_assert(__builtin_ti_module_query(1) == 1);

//--- user-native.cpp
// expected-no-diagnostics
native import both;
int x = f() + only_native();

//--- reexport.cppm
export module reexport;
export native import sql;
export import tgt;
// CHECK: ImportDecl {{.*}} sql native{{$}}
// CHECK: ImportDecl {{.*}} tgt{{$}}

//--- reexport-user.cpp
import reexport;
int x = columns() + g();
// CHECK: ImportDecl {{.*}} sql native{{$}}
// CHECK: ImportDecl {{.*}} tgt{{$}}

//--- import-errors.cpp
native import sql;
import sql;          // expected-error {{module 'sql' has no target version; it has only the native version}}
native import tgt;   // expected-error {{module 'tgt' has no native version; it has only the target version}}

//--- wrong-file.cpp
import sql;          // expected-error {{module 'sql' has no target version; it has only the native version}}

//--- impl.cpp
native module tgt;   // expected-error {{module 'tgt' has no native version; it has only the target version}}

//--- impl2.cpp
native target module tgt;   // expected-error {{this unit of module 'tgt' is in the native and target versions, but module 'tgt' has only the target version}}

//--- gmf-mismatch.cppm
module;
export native target module m;   // expected-error {{the global module fragment is introduced for the target version, but the module declaration names the native and target versions}}

//--- twice.cppm
export native native module tw;  // expected-error {{'native' is written twice}}

//--- part.cppm
export native target module pm:part;
export int p();

//--- primary.cppm
export module pm;
export import :part;   // expected-error {{partition 'pm:part' is in the native and target versions, but module 'pm' has only the target version}}

//--- scan.txt
// TARGET-NOT: "provides"
// NATIVE: "provides"
// NATIVE: "logical-name": "sql"
