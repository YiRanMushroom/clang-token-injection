// recon/spec/behavior.md 4.6: the compiles for the native machine (the native
// version, the target version for native code) are scanned as they are
// compiled: with -fnative-machine and the target's native compile options.
// UNSUPPORTED: system-windows

// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: sed -e "s|DIR|%/t|g" -e "s|CLANG|%clang|g" %t/cdb.json.in > %t/compile_commands.json
// RUN: sed -e "s|DIR|%/t|g" %t/targets.json.in > %t/targets.json
// RUN: clang-scan-deps -format=gcpp-plan -compilation-database=%t/compile_commands.json \
// RUN:   -gcpp-targets=%t/targets.json -gcpp-dir=%t/g
// RUN: FileCheck %s -DPREFIX=%/t < %t/g/plan.json

// The native version finds the header only through the native compile
// options, and imports cfg; cfg for the native machine imports ext only with
// them.
// CHECK:       "provides": "cfg@for-native",
// CHECK-NEXT:  "requires": ["ext@for-native"],
// CHECK:       "requires": ["geo@native", "cfg@for-native"],
// CHECK:       "imported": [
// CHECK-NEXT:    {
// CHECK-NEXT:      "name": "ext@for-native",

//--- natinc/nat.h
#ifndef NATIVE_OPT
#error the native compile options are missing
#endif
inline int nat() { return 2; }

//--- pkg/ext.cppm
export module ext;
export int one() { return 1; }

//--- cfg.cppm
export module cfg;
#ifdef NATIVE_OPT
import ext;
#endif
export int base() { return 40; }

//--- geo.cppm
export module geo;
export int answer();

//--- geo_impl.cpp
native module;
#include <nat.h>
native module geo;
import cfg;
int geo_native() { return base() + nat(); }

//--- cdb.json.in
[
{ "directory": "DIR", "file": "DIR/cfg.cppm", "output": "DIR/cfg.o",
  "arguments": ["CLANG", "-std=c++26", "-freflection", "-ftoken-injection", "-c", "DIR/cfg.cppm", "-o", "DIR/cfg.o"] },
{ "directory": "DIR", "file": "DIR/geo.cppm", "output": "DIR/geo.o",
  "arguments": ["CLANG", "-std=c++26", "-freflection", "-ftoken-injection", "-c", "DIR/geo.cppm", "-o", "DIR/geo.o"] },
{ "directory": "DIR", "file": "DIR/geo_impl.cpp", "output": "DIR/geo_impl.o",
  "arguments": ["CLANG", "-std=c++26", "-freflection", "-ftoken-injection", "-c", "DIR/geo_impl.cpp", "-o", "DIR/geo_impl.o"] }
]

//--- targets.json.in
{ "version": 1, "targets": [
  { "name": "lib", "kind": "static",
    "sources": [ { "file": "DIR/cfg.cppm", "object": "DIR/cfg.o" },
                 { "file": "DIR/geo.cppm", "object": "DIR/geo.o" },
                 { "file": "DIR/geo_impl.cpp", "object": "DIR/geo_impl.o" } ],
    "links": [], "link": [], "file": "DIR/liblib.a",
    "native-compile-options": ["-IDIR/natinc", "-DNATIVE_OPT=1"],
    "native-link": [], "native-link-options": [],
    "imported-modules": [ { "name": "ext", "source": "DIR/pkg/ext.cppm" } ] }
] }
