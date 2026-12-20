// recon/spec/behavior.md 4.6: in a build for the program's machine, a
// project target named in native-link whose build waits for the native step
// (its compiles load native code) gets a native copy, and the native link
// uses it, not the target's file (B16). An executable in native-link is an
// error, and so is a cycle in the native step; both name the targets.
// UNSUPPORTED: system-windows

// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: sed -e "s|DIR|%/t|g" -e "s|CLANG|%clang|g" %t/cdb.json.in > %t/compile_commands.json
// RUN: sed -e "s|DIR|%/t|g" %t/targets.json.in > %t/targets.json
// RUN: clang-scan-deps -format=gcpp-plan -compilation-database=%t/compile_commands.json \
// RUN:   -gcpp-targets=%t/targets.json -gcpp-dir=%t/g
// RUN: FileCheck %s -DPREFIX=%/t < %t/g/plan.json
// RUN: FileCheck %s --check-prefix=PLAIN -DPREFIX=%/t < %t/g/plan.json

// p.cppm is compiled without token injection: a target unit, so it has no
// native version to compile.
// PLAIN:      "provides": "p",
// PLAIN:      "file": "[[PREFIX]]/p.cppm",
// PLAIN-NEXT: "module-version": "native",
// PLAIN-NEXT: "machine": "native",
// PLAIN-NEXT: "needed": false

// CHECK:       "cross": false,
// util loads native code: its copy has its third compile.
// CHECK:       "target": "util",
// CHECK-NEXT:  "kind": "copy-static",
// CHECK-NEXT:  "inputs": ["[[PREFIX]]/u.fn.o"],
// plain does not: it gets no copy, and its file is linked.
// CHECK-NOT:   "kind": "copy-static",
// CHECK:       "target": "app",
// CHECK-NEXT:  "kind": "native",
// CHECK-NEXT:  "inputs": ["[[PREFIX]]/n.n.o", "[[PREFIX]]/g/native/libutil.native-copy.a", "[[PREFIX]]/libplain.a"],

// RUN: sed -e "s|DIR|%/t|g" %t/targets-exe.json.in > %t/targets-exe.json
// RUN: not clang-scan-deps -format=gcpp-plan -compilation-database=%t/compile_commands.json \
// RUN:   -gcpp-targets=%t/targets-exe.json -gcpp-dir=%t/g 2>&1 | FileCheck %s --check-prefix=EXE
// EXE: target 'app' cannot native-link executable 'tool'

// lib's native library links util's copy, whose compile loads lib's native
// library.
// RUN: sed -e "s|DIR|%/t|g" %t/targets-cycle.json.in > %t/targets-cycle.json
// RUN: not clang-scan-deps -format=gcpp-plan -compilation-database=%t/compile_commands.json \
// RUN:   -gcpp-targets=%t/targets-cycle.json -gcpp-dir=%t/g 2>&1 | FileCheck %s --check-prefix=CYCLE
// CYCLE:      the native step has a cycle:
// CYCLE-DAG:  the native library of 'lib' needs
// CYCLE-DAG:  the native copy of 'util' needs
// CYCLE-DAG:  the compile of [[PREFIX:.*]]/u.cppm for the native machine (target 'util') needs

//--- u.cppm
export module u;
export int one() { return 1; }

//--- p.cppm
export module p;
export int two() { return 2; }

//--- n.cppm
native target module;
export native target module n;
export int answer() { return 42; }

//--- cdb.json.in
[
{ "directory": "DIR", "file": "DIR/u.cppm", "output": "DIR/u.o",
  "arguments": ["CLANG", "-std=c++26", "-freflection", "-ftoken-injection", "@DIR/g/load/util.rsp", "-c", "DIR/u.cppm", "-o", "DIR/u.o"] },
{ "directory": "DIR", "file": "DIR/p.cppm", "output": "DIR/p.o",
  "arguments": ["CLANG", "-std=c++26", "-c", "DIR/p.cppm", "-o", "DIR/p.o"] },
{ "directory": "DIR", "file": "DIR/n.cppm", "output": "DIR/n.o",
  "arguments": ["CLANG", "-std=c++26", "-freflection", "-ftoken-injection", "-c", "DIR/n.cppm", "-o", "DIR/n.o"] }
]

//--- targets.json.in
{ "version": 1, "targets": [
  { "name": "util", "kind": "static",
    "sources": [ { "file": "DIR/u.cppm", "object": "DIR/u.o" } ],
    "links": [], "link": [], "file": "DIR/libutil.a",
    "native-compile-options": [], "native-link": [], "native-link-options": [],
    "imported-modules": [] },
  { "name": "plain", "kind": "static",
    "sources": [ { "file": "DIR/p.cppm", "object": "DIR/p.o" } ],
    "links": [], "link": [], "file": "DIR/libplain.a",
    "native-compile-options": [], "native-link": [], "native-link-options": [],
    "imported-modules": [] },
  { "name": "app", "kind": "executable",
    "sources": [ { "file": "DIR/n.cppm", "object": "DIR/n.o" } ],
    "links": [], "link": [], "file": null,
    "native-compile-options": [], "native-link": [ { "target": "util" }, { "target": "plain" } ],
    "native-link-options": [], "imported-modules": [] }
] }

//--- targets-exe.json.in
{ "version": 1, "targets": [
  { "name": "tool", "kind": "executable",
    "sources": [ { "file": "DIR/p.cppm", "object": "DIR/p.o" } ],
    "links": [], "link": [], "file": "DIR/tool",
    "native-compile-options": [], "native-link": [], "native-link-options": [],
    "imported-modules": [] },
  { "name": "app", "kind": "executable",
    "sources": [ { "file": "DIR/n.cppm", "object": "DIR/n.o" } ],
    "links": [], "link": [], "file": null,
    "native-compile-options": [], "native-link": [ { "target": "tool" } ],
    "native-link-options": [], "imported-modules": [] }
] }

//--- targets-cycle.json.in
{ "version": 1, "targets": [
  { "name": "lib", "kind": "static",
    "sources": [ { "file": "DIR/n.cppm", "object": "DIR/n.o" } ],
    "links": [], "link": [], "file": "DIR/liblib.a",
    "native-compile-options": [], "native-link": [ { "target": "util" } ],
    "native-link-options": [], "imported-modules": [] },
  { "name": "util", "kind": "static",
    "sources": [ { "file": "DIR/u.cppm", "object": "DIR/u.o" } ],
    "links": ["lib"], "link": [], "file": "DIR/libutil.a",
    "native-compile-options": [], "native-link": [], "native-link-options": [],
    "imported-modules": [] },
  { "name": "plain", "kind": "static",
    "sources": [ { "file": "DIR/p.cppm", "object": "DIR/p.o" } ],
    "links": [], "link": [], "file": "DIR/libplain.a",
    "native-compile-options": [], "native-link": [], "native-link-options": [],
    "imported-modules": [] }
] }
