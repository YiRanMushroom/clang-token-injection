// recon/spec/behavior.md 4.5, example 1: module declarations. `native` and
// `target` before `module` say which versions a unit is part of; a unit is
// compiled only for the versions it names, and is empty in the other build
// (not preprocessed).

// REQUIRES: cxx-stdlib
// DEFINE: %{cc} = %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators
// DEFINE: %{nat} = -fmodule-version=native -fnative-machine
// RUN: rm -rf %t && split-file %s %t && cd %t

// RUN: %{cc} --precompile app_util.cppm -o app_util.pcm
// RUN: %{cc} %{nat} --precompile app_util.cppm -o app_util.n.pcm
// RUN: not grep -q "gcpp empty module" app_util.pcm
// RUN: FileCheck %s --check-prefix=TARGET-ONLY -DM=app_util < app_util.n.pcm

// RUN: %{cc} --precompile app_util2.cppm -o app_util2.pcm
// RUN: %{cc} %{nat} --precompile app_util2.cppm -o app_util2.n.pcm
// RUN: not grep -q "gcpp empty module" app_util2.pcm
// RUN: FileCheck %s --check-prefix=TARGET-ONLY -DM=app_util2 < app_util2.n.pcm

// RUN: %{cc} --precompile sql.cppm -o sql.pcm
// RUN: %{cc} %{nat} --precompile sql.cppm -o sql.n.pcm
// RUN: FileCheck %s --check-prefix=NATIVE-ONLY -DM=sql < sql.pcm
// RUN: not grep -q "gcpp empty module" sql.n.pcm

// RUN: %{cc} --precompile db_types.cppm -o db-types.pcm
// RUN: %{cc} %{nat} --precompile db_types.cppm -o db-types.n.pcm
// RUN: not grep -q "gcpp empty module" db-types.pcm
// RUN: not grep -q "gcpp empty module" db-types.n.pcm

// RUN: %{cc} --precompile db.cppm -o db.pcm -fmodule-file=db:types=db-types.pcm
// RUN: %{cc} %{nat} --precompile db.cppm -o db.n.pcm -fmodule-file=db:types@native=db-types.n.pcm
// RUN: not grep -q "gcpp empty module" db.pcm
// RUN: not grep -q "gcpp empty module" db.n.pcm

// RUN: %{cc} --precompile db2.cppm -o db2.pcm
// RUN: %{cc} %{nat} --precompile db2.cppm -o db2.n.pcm
// RUN: not grep -q "gcpp empty module" db2.pcm
// RUN: not grep -q "gcpp empty module" db2.n.pcm

// The implementation units: each is compiled in its version and empty in
// the other build, where it needs no module file.
// RUN: %{cc} %{nat} -fsyntax-only -Xclang -verify db_native.cpp -fmodule-file=db@native=db.n.pcm -fmodule-file=db:types@native=db-types.n.pcm
// RUN: %{cc} -fsyntax-only -Xclang -verify db_native.cpp
// RUN: %{cc} -fsyntax-only -Xclang -verify db_target.cpp -fmodule-file=db=db.pcm -fmodule-file=db:types=db-types.pcm
// RUN: %{cc} %{nat} -fsyntax-only -Xclang -verify db_target.cpp

// TARGET-ONLY:      gcpp empty module
// TARGET-ONLY-NEXT: module [[M]]
// TARGET-ONLY-NEXT: versions target
// NATIVE-ONLY:      gcpp empty module
// NATIVE-ONLY-NEXT: module [[M]]
// NATIVE-ONLY-NEXT: versions native

//--- app_util.cppm
export module app_util;                 // target only (the default)
#ifdef __GCPP_NATIVE__
#error not compiled in the native build
#endif
//--- app_util2.cppm
export target module app_util2;         // the same, written out
#ifdef __GCPP_NATIVE__
#error not compiled in the native build
#endif
//--- sql.cppm
export native module sql;               // native only: never compiled for the program
#ifndef __GCPP_NATIVE__
#error not compiled for the program
#endif
//--- db.cppm
export native target module db;         // both versions
import :types;
#ifdef __GCPP_NATIVE__
export row native_side();
#else
export row target_side();
#endif
//--- db2.cppm
export target native module db2;        // the same
export int both();
//--- db_native.cpp
// expected-no-diagnostics
native module db;                       // an implementation unit of db, native version only
#ifndef __GCPP_NATIVE__
#error not compiled for the program
#endif
row native_side() { return {1}; }
//--- db_target.cpp
// expected-no-diagnostics
module db;                              // an implementation unit of db, target version only
#ifdef __GCPP_NATIVE__
#error not compiled in the native build
#endif
row target_side() { return {2}; }
//--- db_types.cppm
native target module db:types;          // an implementation partition in both versions
struct row { int id; };
