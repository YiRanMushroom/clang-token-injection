// REQUIRES: cxx-stdlib
// RUN: rm -rf %t && split-file %s %t && cd %t
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection
// DEFINE: %{native} = -Xclang -fgcpp-native-build
// DEFINE: %{nmf} = -Xclang -fnative-import-file=
// DEFINE: %{tif} = -Xclang -ftarget-import-file=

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
// Precompiling a unit in the build that skips it writes the module file of an
// empty compile (4.6), which names the module's versions.
// RUN: %{cc} %{native} --precompile tgt.cppm -o tgt.n.pcm
// RUN: FileCheck %s --check-prefix=EMPTY-TGT < tgt.n.pcm
// RUN: %{cc} --precompile sql.cppm -o sql.t.pcm
// RUN: FileCheck %s --check-prefix=EMPTY-SQL < sql.t.pcm
// EMPTY-TGT:      gcpp empty module
// EMPTY-TGT-NEXT: module tgt
// EMPTY-TGT-NEXT: versions target
// EMPTY-SQL:      gcpp empty module
// EMPTY-SQL-NEXT: module sql
// EMPTY-SQL-NEXT: versions native

// import / native import pick the version, the importer the target it is
// compiled for (four cases). The two versions are unrelated modules: a unit
// may import both, and what they declare follows the usual rules. The other
// version comes from the module builder, here from -fnative-import-file= in
// the program's build and -fmodule-file= or -ftarget-import-file= (where
// the native version of the same module is given with -fmodule-file=) in
// the native build. `export native import` re-exports the native version.
// RUN: %{cc} -fsyntax-only user.cpp -Xclang -verify %{nmf}sql=sql.n.pcm -fmodule-file=both=both.t.pcm
// RUN: %{cc} %{native} -fsyntax-only user-native.cpp -Xclang -verify -fmodule-file=both=both.n.pcm
// RUN: %{cc} -fsyntax-only user-both.cpp -Xclang -verify -Xclang -verify-ignore-unexpected=note %{nmf}both2=both2.n.pcm -fmodule-file=both2=both2.t.pcm
// RUN: %{cc} %{native} -fsyntax-only user-both.cpp -Xclang -verify -Xclang -verify-ignore-unexpected=note -fmodule-file=both2=both2.n.pcm %{tif}both2=both2.t.pcm
// RUN: %{cc} %{native} -fsyntax-only both2-impl.cpp -Xclang -verify -fmodule-file=both2=both2.n.pcm %{tif}both2=both2.t.pcm
// RUN: %{cc} %{native} -fsyntax-only native-unit.cppm -Xclang -verify -fmodule-file=both=both.n.pcm -fmodule-file=tgt=tgt.t.pcm
// RUN: %{cc} -Xclang -ast-dump -fsyntax-only reexport.cppm %{nmf}sql=sql.n.pcm -fmodule-file=tgt=tgt.t.pcm | FileCheck reexport.cppm
// RUN: %{cc} --precompile reexport.cppm -o reexport.pcm %{nmf}sql=sql.n.pcm -fmodule-file=tgt=tgt.t.pcm
// RUN: %{cc} -Xclang -ast-dump-all -fsyntax-only reexport-user.cpp -fmodule-file=reexport=reexport.pcm -fmodule-file=tgt=tgt.t.pcm %{nmf}sql=sql.n.pcm | FileCheck reexport-user.cpp

// Errors.
// RUN: %{cc} -fsyntax-only import-errors.cpp -Xclang -verify %{nmf}sql=sql.n.pcm %{nmf}tgt=tgt.t.pcm
// RUN: %{cc} %{native} -fsyntax-only native-import-errors.cpp -Xclang -verify -fmodule-file=tgt=tgt.t.pcm
// RUN: %{cc} -fsyntax-only wrong-file.cpp -Xclang -verify -fmodule-file=sql=sql.n.pcm
// RUN: %{cc} %{native} -fsyntax-only impl.cpp -Xclang -verify -fmodule-file=tgt=tgt.t.pcm
// RUN: %{cc} -fsyntax-only impl2.cpp -Xclang -verify -fmodule-file=tgt=tgt.t.pcm
// RUN: %{cc} -fsyntax-only gmf-mismatch.cppm -Xclang -verify
// RUN: %{cc} %{native} -fsyntax-only twice.cppm -Xclang -verify
// RUN: %{cc} --precompile part.cppm -o part.pcm
// RUN: %{cc} -fsyntax-only primary.cppm -Xclang -verify -fmodule-file=pm:part=part.pcm

// A module file records its case, version and target; an import checks both.
// RUN: %{cc} %{native} --target=aarch64-linux-gnu --precompile both2.cppm -o both2.n.arm.pcm
// RUN: not %{cc} --target=x86_64-linux-gnu -fsyntax-only native-user.cpp %{nmf}both2=both2.n.arm.pcm 2>&1 | FileCheck case.txt
// RUN: not %{cc} %{native} --target=x86_64-linux-gnu -fsyntax-only native-user.cpp -fmodule-file=both2=both2.n.arm.pcm 2>&1 | FileCheck case.txt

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
// Both versions of a module are different modules, and both declare h:
// ill-formed by the ordinary rules.
// expected-error@both2.cppm:2 {{declaration 'h' attached to named module 'both2' cannot be attached to other modules}}
import both2;
native import both2;
int x = h();

//--- both2-impl.cpp
// expected-no-diagnostics
// Native both2 may import target both2: another module (not a self-import).
native module both2;
import both2;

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

//--- native-import-errors.cpp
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

//--- native-user.cpp
native import both2;
int x = h();

//--- case.txt
// CHECK: error: precompiled file 'both2.n.arm.pcm' was compiled for the target 'aarch64-unknown-linux-gnu' but the current translation unit is being compiled for target 'x86_64-unknown-linux-gnu'

//--- scan.txt
// The build that skips the unit: its name, nothing required (4.5).
// TARGET: "provides"
// TARGET: "logical-name": "sql"
// TARGET-NOT: "requires"
// NATIVE: "provides"
// NATIVE: "logical-name": "sql"
