// recon/spec/behavior.md 4.6, cross builds: a project target named in
// native-link gets a native copy of its third compiles, and a target with a
// needed second or third compile has a native library, linked from those
// objects.
// REQUIRES: x86-registered-target
// UNSUPPORTED: system-windows

// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: sed -e "s|DIR|%/t|g" -e "s|CLANG|%clang|g" %t/cdb.json.in > %t/compile_commands.json
// RUN: sed -e "s|DIR|%/t|g" %t/targets.json.in > %t/targets.json
// RUN: clang-scan-deps -format=gcpp-plan -compilation-database=%t/compile_commands.json \
// RUN:   -gcpp-targets=%t/targets.json -gcpp-dir=%t/g
// RUN: FileCheck %s -DPREFIX=%/t < %t/g/plan.json
// The options are read as the driver reads them: -m32 changes the target
// (B4), and -MT takes its value.
// RUN: sed -e "s|DIR|%/t|g" -e "s|CLANG|%clang|g" %t/cdb-m32.json.in > %t/m32/compile_commands.json
// RUN: clang-scan-deps -format=gcpp-plan -compilation-database=%t/m32/compile_commands.json \
// RUN:   -gcpp-targets=%t/targets.json -gcpp-dir=%t/m32/g
// RUN: FileCheck %s --check-prefix=M32 -DPREFIX=%/t < %t/m32/g/plan.json
// M32:       "cross": true,
// M32:       "kind": "copy-static",

// CHECK:       "cross": true,
// lib: its copy, and its native library, both with its third compile.
// CHECK:       "target": "lib",
// CHECK-NEXT:  "kind": "copy-static",
// CHECK-NEXT:  "inputs": ["[[PREFIX]]/m.fn.o"],
// CHECK:       "target": "lib",
// CHECK-NEXT:  "kind": "native",
// CHECK-NEXT:  "inputs": ["[[PREFIX]]/m.fn.o"],
// CHECK-NEXT:  "outputs": ["[[PREFIX]]/g/native/liblib.native.so"],
// CHECK-NEXT:  "command": [{{.*}}"-shared", "[[PREFIX]]/m.fn.o",{{.*}}]
// app: its second compile, lib's copy (native-link), lib's native library.
// CHECK:       "target": "app",
// CHECK-NEXT:  "kind": "native",
// CHECK-NEXT:  "inputs": ["[[PREFIX]]/n.n.o", "[[PREFIX]]/g/native/liblib.native-copy.a", "[[PREFIX]]/g/native/liblib.native.so"],

//--- m.cppm
export module m;
export int base() { return 40; }

//--- n.cppm
native target module;
export native target module n;
export int answer() { return 42; }

//--- cdb.json.in
[
{ "directory": "DIR", "file": "DIR/m.cppm", "output": "DIR/m.o",
  "arguments": ["CLANG", "--target=i686-linux-gnu", "-fnative-target=x86_64-linux-gnu", "-std=c++26", "-freflection", "-ftoken-injection", "-c", "DIR/m.cppm", "-o", "DIR/m.o"] },
{ "directory": "DIR", "file": "DIR/n.cppm", "output": "DIR/n.o",
  "arguments": ["CLANG", "--target=i686-linux-gnu", "-fnative-target=x86_64-linux-gnu", "-std=c++26", "-freflection", "-ftoken-injection", "-c", "DIR/n.cppm", "-o", "DIR/n.o"] }
]

//--- m32/.keep
//--- cdb-m32.json.in
[
{ "directory": "DIR", "file": "DIR/m.cppm", "output": "DIR/m.o",
  "arguments": ["CLANG", "-m32", "-std=c++26", "-freflection", "-ftoken-injection", "-MD", "-MT", "-m64", "-c", "DIR/m.cppm", "-o", "DIR/m.o"] },
{ "directory": "DIR", "file": "DIR/n.cppm", "output": "DIR/n.o",
  "arguments": ["CLANG", "-m32", "-std=c++26", "-freflection", "-ftoken-injection", "-c", "DIR/n.cppm", "-o", "DIR/n.o"] }
]

//--- targets.json.in
{ "version": 1, "targets": [
  { "name": "lib", "kind": "static",
    "sources": [ { "file": "DIR/m.cppm", "object": "DIR/m.o" } ],
    "links": [], "link": [], "file": "DIR/liblib.a",
    "native-compile-options": [], "native-link": [], "native-link-options": [],
    "imported-modules": [] },
  { "name": "app", "kind": "executable",
    "sources": [ { "file": "DIR/n.cppm", "object": "DIR/n.o" } ],
    "links": ["lib"], "link": [], "file": null,
    "native-compile-options": [], "native-link": [ { "target": "lib" } ], "native-link-options": [],
    "imported-modules": [] }
] }
