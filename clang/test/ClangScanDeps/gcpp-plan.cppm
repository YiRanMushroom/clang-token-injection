// recon/spec/behavior.md 4.6: the plan step (clang-scan-deps
// -format=gcpp-plan) on compile_commands.json and targets.json writes
// plan.json (the three compiles of each unit, the native side's commands, the
// native links, what each target's compiles load) and plan.d; and the logical
// names of the three compiles in P1689.
// UNSUPPORTED: system-windows

// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: sed -e "s|DIR|%/t|g" -e "s|CLANG|%clang|g" %t/cdb.json.in > %t/compile_commands.json
// RUN: sed -e "s|DIR|%/t|g" %t/targets.json.in > %t/targets.json
// RUN: clang-scan-deps -format=gcpp-plan -compilation-database=%t/compile_commands.json \
// RUN:   -gcpp-targets=%t/targets.json -gcpp-dir=%t/g
// RUN: FileCheck %s -DPREFIX=%/t < %t/g/plan.json
// RUN: FileCheck %s --check-prefix=DEPS -DPREFIX=%/t < %t/g/plan.d
// The load file a compile names as a dependency (the CMake package's
// -fdepfile-entry=) is the plan step's output, not its input.
// RUN: not grep load/ %t/g/plan.d

// The same inputs leave every output as it is.
// RUN: cp %t/g/plan.json %t/plan-1.json
// RUN: touch %t/stamp
// RUN: clang-scan-deps -format=gcpp-plan -compilation-database=%t/compile_commands.json \
// RUN:   -gcpp-targets=%t/targets.json -gcpp-dir=%t/g
// RUN: diff %t/g/plan.json %t/plan-1.json
// RUN: find %t/g/plan.json %t/g/plan.d -newer %t/stamp | count 0

// A cached scan the plan does not use is removed; those it uses stay.
// RUN: touch %t/g/scan-cache/stale.json
// RUN: ls %t/g/scan-cache | count 8
// RUN: clang-scan-deps -format=gcpp-plan -compilation-database=%t/compile_commands.json \
// RUN:   -gcpp-targets=%t/targets.json -gcpp-dir=%t/g
// RUN: not ls %t/g/scan-cache/stale.json
// RUN: ls %t/g/scan-cache | count 7

// P1689 names of the compiles.
// RUN: sed -e "s|DIR|%/t|g" -e "s|CLANG|%clang|g" %t/cdb2.json.in > %t/cdb2.json
// RUN: clang-scan-deps -format=p1689 -compilation-database %t/cdb2.json > %t/p1689.json
// RUN: FileCheck %s --check-prefix=P1689 < %t/p1689.json

// CHECK:      {
// CHECK-NEXT:   "version": 1,
// CHECK-NEXT:   "dir": "[[PREFIX]]/g",
// CHECK-NEXT:   "cross": false,
// CHECK-NEXT:   "compiles": [
// CHECK-NEXT:     {
// CHECK-NEXT:       "file": "[[PREFIX]]/util.cppm",
// CHECK-NEXT:       "module-version": "target",
// CHECK-NEXT:       "machine": "program",
// CHECK-NEXT:       "needed": true,
// CHECK-NEXT:       "provides": "util",
// CHECK-NEXT:       "requires": [],
// CHECK-NEXT:       "command": [{{.*}}"-c", "[[PREFIX]]/util.cppm", "-o", "[[PREFIX]]/util.o"]
// CHECK-NEXT:     },
// util has no native version.
// CHECK-NEXT:     {
// CHECK-NEXT:       "file": "[[PREFIX]]/util.cppm",
// CHECK-NEXT:       "module-version": "native",
// CHECK-NEXT:       "machine": "native",
// CHECK-NEXT:       "needed": false
// CHECK-NEXT:     },
// util for the native machine: cfg's native version imports it.
// CHECK-NEXT:     {
// CHECK-NEXT:       "file": "[[PREFIX]]/util.cppm",
// CHECK-NEXT:       "module-version": "target",
// CHECK-NEXT:       "machine": "native",
// CHECK-NEXT:       "needed": true,
// CHECK-NEXT:       "provides": "util@for-native",
// CHECK-NEXT:       "requires": [],
// CHECK-NEXT:       "command": [{{.*}}"-fnative-machine", {{.*}}"-c", "[[PREFIX]]/util.cppm", "-o", "[[PREFIX]]/util.fn.o", "-fmodule-output=[[PREFIX]]/util.fn.pcm", "-MD", "-MF", "[[PREFIX]]/util.fn.o.d"],
// CHECK-NEXT:       "inputs": ["[[PREFIX]]/util.cppm"],
// CHECK-NEXT:       "order": [],
// CHECK-NEXT:       "outputs": ["[[PREFIX]]/util.fn.o", "[[PREFIX]]/util.fn.pcm"],
// CHECK-NEXT:       "depfile": "[[PREFIX]]/util.fn.o.d"
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "file": "[[PREFIX]]/cfg.cppm",
// CHECK-NEXT:       "module-version": "target",
// CHECK-NEXT:       "machine": "program",
// CHECK-NEXT:       "needed": true,
// CHECK-NEXT:       "provides": "cfg",
// CHECK-NEXT:       "requires": ["util"],
// CHECK-NEXT:       "command": [
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "file": "[[PREFIX]]/cfg.cppm",
// CHECK-NEXT:       "module-version": "native",
// CHECK-NEXT:       "machine": "native",
// CHECK-NEXT:       "needed": true,
// CHECK-NEXT:       "provides": "cfg@native",
// CHECK-NEXT:       "requires": ["util@for-native"],
// CHECK-NEXT:       "command": [{{.*}}"-fmodule-version=native", "-fnative-machine", {{.*}}"-o", "[[PREFIX]]/cfg.n.o", "-fmodule-output=[[PREFIX]]/cfg.n.pcm", "-fnative-module-dir=[[PREFIX]]/g/native-modules", "-fmodule-file=util@for-native=[[PREFIX]]/util.fn.pcm", "-MD", "-MF", "[[PREFIX]]/cfg.n.o.d"],
// CHECK-NEXT:       "inputs": ["[[PREFIX]]/cfg.cppm", "[[PREFIX]]/util.fn.pcm"],
// CHECK-NEXT:       "order": [],
// CHECK-NEXT:       "outputs": ["[[PREFIX]]/cfg.n.o", "[[PREFIX]]/cfg.n.pcm"],
// CHECK-NEXT:       "depfile": "[[PREFIX]]/cfg.n.o.d"
// CHECK-NEXT:     },
// No native code imports cfg.
// CHECK-NEXT:     {
// CHECK-NEXT:       "file": "[[PREFIX]]/cfg.cppm",
// CHECK-NEXT:       "module-version": "target",
// CHECK-NEXT:       "machine": "native",
// CHECK-NEXT:       "needed": false
// CHECK-NEXT:     },
// A non-module unit: only its first compile.
// CHECK-NEXT:     {
// CHECK-NEXT:       "file": "[[PREFIX]]/main.cpp",
// CHECK-NEXT:       "module-version": "target",
// CHECK-NEXT:       "machine": "program",
// CHECK-NEXT:       "needed": true,
// CHECK-NEXT:       "requires": ["cfg"],
// CHECK:            "file": "[[PREFIX]]/main.cpp",
// CHECK-NEXT:       "module-version": "native",
// CHECK-NEXT:       "machine": "native",
// CHECK-NEXT:       "needed": false
// CHECK:            "file": "[[PREFIX]]/main.cpp",
// CHECK-NEXT:       "module-version": "target",
// CHECK-NEXT:       "machine": "native",
// CHECK-NEXT:       "needed": false
// CHECK-NEXT:     }
// CHECK-NEXT:   ],
// CHECK-NEXT:   "imported": [],
// The native library of lib: its native versions and the units they import.
// CHECK-NEXT:   "links": [
// CHECK-NEXT:     {
// CHECK-NEXT:       "target": "lib",
// CHECK-NEXT:       "kind": "native",
// CHECK-NEXT:       "inputs": ["[[PREFIX]]/util.fn.o", "[[PREFIX]]/cfg.n.o"],
// CHECK-NEXT:       "outputs": ["[[PREFIX]]/g/native/liblib.native.so"],
// CHECK-NEXT:       "command": [{{.*}}"-fnative-machine", "-shared", "[[PREFIX]]/util.fn.o", "[[PREFIX]]/cfg.n.o", {{.*}}"-o", "[[PREFIX]]/g/native/liblib.native.so"]
// CHECK-NEXT:     }
// CHECK-NEXT:   ],
// What the compiles of each target load: lib's own native library, and for
// app the library of lib, which it links.
// CHECK-NEXT:   "targets": [
// CHECK-NEXT:     {
// CHECK-NEXT:       "name": "lib",
// CHECK-NEXT:       "load": ["-fnative-macro-lib=[[PREFIX]]/g/native/liblib.native.so", "-fnative-module-dir=[[PREFIX]]/g/native-modules"]
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "name": "app",
// CHECK-NEXT:       "load": ["-fnative-macro-lib=[[PREFIX]]/g/native/liblib.native.so", "-fnative-module-dir=[[PREFIX]]/g/native-modules"]
// CHECK-NEXT:     }
// CHECK-NEXT:   ],
// CHECK-NEXT:   "runtime-path": [{{.*}}]
// CHECK-NEXT: }

// DEPS: g/plan.json: \
// DEPS-DAG: [[PREFIX]]/util.cppm
// DEPS-DAG: [[PREFIX]]/cfg.cppm
// DEPS-DAG: [[PREFIX]]/compile_commands.json
// DEPS-DAG: [[PREFIX]]/targets.json

// Rules in the order of their outputs.
// P1689:      "primary-output": "{{.*}}/cfg.n.o",
// P1689:      "logical-name": "cfg@native"
// P1689:      "requires": [
// P1689-NEXT: {
// P1689-NEXT: "logical-name": "util@for-native"
// P1689:      "primary-output": "{{.*}}/util.fn.o",
// P1689:      "logical-name": "util@for-native"
// P1689-NOT:  "requires"
// P1689:      "primary-output": "{{.*}}/util.n.o",
// P1689:      "logical-name": "util@native"
// P1689-NOT:  "requires"

//--- util.cppm
export module util;
export int twice(int x) { return 2 * x; }

//--- cfg.cppm
native target module;
export native target module cfg;
import util;
export int answer() { return twice(21); }

//--- main.cpp
import cfg;
int main() { return answer() == 42 ? 0 : 1; }

//--- cdb.json.in
[
{ "directory": "DIR", "file": "DIR/util.cppm", "output": "DIR/util.o",
  "arguments": ["CLANG", "-std=c++26", "-freflection", "-ftoken-injection", "-c", "DIR/util.cppm", "-o", "DIR/util.o"] },
{ "directory": "DIR", "file": "DIR/cfg.cppm", "output": "DIR/cfg.o",
  "arguments": ["CLANG", "-std=c++26", "-freflection", "-ftoken-injection", "-c", "DIR/cfg.cppm", "-o", "DIR/cfg.o"] },
{ "directory": "DIR", "file": "DIR/main.cpp", "output": "DIR/main.o",
  "arguments": ["CLANG", "-std=c++26", "-freflection", "-ftoken-injection", "@DIR/g/load/app.rsp", "-Xclang", "-fdepfile-entry=DIR/g/load/app.rsp", "-c", "DIR/main.cpp", "-o", "DIR/main.o"] },
{ "directory": "DIR", "file": "DIR/other.cpp", "output": "DIR/other.o",
  "arguments": ["CLANG", "-std=c++26", "-c", "DIR/other.cpp", "-o", "DIR/other.o"] }
]

//--- other.cpp
// In the database, in no target: not planned.
int other;

//--- targets.json.in
{ "version": 1, "targets": [
  { "name": "lib", "kind": "static",
    "sources": [ { "file": "DIR/util.cppm", "object": "DIR/util.o" },
                 { "file": "DIR/cfg.cppm", "object": "DIR/cfg.o" } ],
    "links": [], "link": [], "file": "DIR/liblib.a",
    "native-compile-options": [], "native-link": [], "native-link-options": [],
    "imported-modules": [] },
  { "name": "app", "kind": "executable",
    "sources": [ { "file": "DIR/main.cpp", "object": "DIR/main.o" } ],
    "links": ["lib"], "link": [], "file": null,
    "native-compile-options": [], "native-link": [], "native-link-options": [],
    "imported-modules": [] }
] }

//--- cdb2.json.in
[
{ "directory": "DIR", "file": "DIR/util.cppm", "output": "DIR/util.n.o",
  "arguments": ["CLANG", "-fmodule-version=native", "-fnative-machine", "-std=c++26", "-freflection", "-ftoken-injection", "-c", "DIR/util.cppm", "-o", "DIR/util.n.o"] },
{ "directory": "DIR", "file": "DIR/util.cppm", "output": "DIR/util.fn.o",
  "arguments": ["CLANG", "-fnative-machine", "-std=c++26", "-freflection", "-ftoken-injection", "-c", "DIR/util.cppm", "-o", "DIR/util.fn.o"] },
{ "directory": "DIR", "file": "DIR/cfg.cppm", "output": "DIR/cfg.n.o",
  "arguments": ["CLANG", "-fmodule-version=native", "-fnative-machine", "-std=c++26", "-freflection", "-ftoken-injection", "-c", "DIR/cfg.cppm", "-o", "DIR/cfg.n.o"] }
]
