// recon/spec/behavior.md 4.6: the plan step (clang-scan-deps
// -format=gcpp-plan), the logical names of the four compiles in P1689, and
// compiles that read the plan (-fgcpp-plan=): an empty compile provides its
// name and writes a module file that importing diagnoses.
// UNSUPPORTED: system-windows

// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: sed -e "s|DIR|%/t|g" -e "s|CLANG|%clang|g" %t/cdb.json.in > %t/compile_commands.json
// RUN: clang-scan-deps -format=gcpp-plan -compilation-database=%t/compile_commands.json \
// RUN:   -o %t/plan.json -gcpp-plan-dir=%t/plan -MF %t/plan.d
// RUN: FileCheck %s -DPREFIX=%/t -DCLANG=%clang < %t/plan.json
// RUN: FileCheck %s --check-prefix=DEPS -DPREFIX=%/t < %t/plan.d
// RUN: ls %t/plan | grep -c json | FileCheck %s --check-prefix=COUNT

// The same inputs leave every output as it is.
// RUN: cp %t/plan.json %t/plan-1.json
// RUN: touch %t/stamp
// RUN: clang-scan-deps -format=gcpp-plan -compilation-database=%t/compile_commands.json \
// RUN:   -o %t/plan.json -gcpp-plan-dir=%t/plan -MF %t/plan.d
// RUN: diff %t/plan.json %t/plan-1.json
// RUN: find %t/plan.json %t/plan.d %t/plan -newer %t/stamp -name '*.json' | count 0

// P1689 names of the compiles, with the plan: a compile the plan does not
// need provides its name and requires nothing.
// RUN: sed -e "s|DIR|%/t|g" -e "s|CLANG|%clang|g" %t/cdb2.json.in > %t/cdb2.json
// RUN: clang-scan-deps -format=p1689 -compilation-database %t/cdb2.json > %t/p1689.json
// RUN: FileCheck %s --check-prefix=P1689 < %t/p1689.json

// The compiles: the needed ones, and an empty one, whose module file
// importing diagnoses.
// RUN: cd %t
// DEFINE: %{base} = %clang -std=c++26 -freflection -ftoken-injection -fdecorators
// DEFINE: %{cc} = %{base} -fgcpp-plan=%t/plan
// RUN: %{cc} -fnative-machine -c util.cppm -fmodule-output=util.fn.pcm -o util.fn.o
// RUN: %{cc} -fmodule-version=native -fnative-machine -c cfg.cppm -fmodule-output=cfg.n.pcm \
// RUN:   -fmodule-file=util@for-native=util.fn.pcm -o cfg.n.o -MD -MF cfg.n.d
// RUN: FileCheck %s --check-prefix=DEPFILE < cfg.n.d
// RUN: %{cc} -fnative-machine -c cfg.cppm -fmodule-output=cfg.fn.pcm -o cfg.fn.o
// RUN: FileCheck %s --check-prefix=MARKER < cfg.fn.pcm
// RUN: not %{base} -fnative-machine -c use.cpp -fmodule-file=cfg@for-native=cfg.fn.pcm -o use.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=EMPTY
// A 4.5 empty unit (util has no native version): its marker says so.
// RUN: %{base} -fmodule-version=native -c util.cppm -fmodule-output=util.nt.pcm -o util.nt.o
// RUN: not %{base} -fmodule-version=native -c use-util.cpp \
// RUN:   -fmodule-file=util@native-for-program=util.nt.pcm -o use-util.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=EMPTY-45

// CHECK:      {
// CHECK-NEXT:   "version": 1,
// CHECK-NEXT:   "compiles": [
// CHECK-NEXT:     {
// CHECK-NEXT:       "file": "[[PREFIX]]/util.cppm",
// CHECK-NEXT:       "module-version": "target",
// CHECK-NEXT:       "machine": "program",
// CHECK-NEXT:       "needed": true,
// CHECK-NEXT:       "provides": "util",
// CHECK-NEXT:       "requires": [],
// CHECK-NEXT:       "command": ["[[CLANG]]", "-std=c++26", "-freflection", "-ftoken-injection", "-fdecorators", "-c", "[[PREFIX]]/util.cppm", "-o", "[[PREFIX]]/util.o"]
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "file": "[[PREFIX]]/util.cppm",
// CHECK-NEXT:       "module-version": "native",
// CHECK-NEXT:       "machine": "native",
// CHECK-NEXT:       "needed": false,
// CHECK-NEXT:       "command": ["[[CLANG]]", "-fmodule-version=native", "-fnative-machine", "-std=c++26", "-freflection", "-ftoken-injection", "-fdecorators", "-c", "[[PREFIX]]/util.cppm", "-o", "[[PREFIX]]/util.n.o", "-fmodule-output=[[PREFIX]]/util.n.pcm"]
// CHECK-NEXT:     },
// util compiled for the native machine: cfg's native version imports it.
// CHECK-NEXT:     {
// CHECK-NEXT:       "file": "[[PREFIX]]/util.cppm",
// CHECK-NEXT:       "module-version": "target",
// CHECK-NEXT:       "machine": "native",
// CHECK-NEXT:       "needed": true,
// CHECK-NEXT:       "provides": "util@for-native",
// CHECK-NEXT:       "requires": [],
// CHECK-NEXT:       "command": ["[[CLANG]]", "-fnative-machine", "-std=c++26", "-freflection", "-ftoken-injection", "-fdecorators", "-c", "[[PREFIX]]/util.cppm", "-o", "[[PREFIX]]/util.fn.o", "-fmodule-output=[[PREFIX]]/util.fn.pcm"]
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "file": "[[PREFIX]]/util.cppm",
// CHECK-NEXT:       "module-version": "native",
// CHECK-NEXT:       "machine": "program",
// CHECK-NEXT:       "needed": false,
// CHECK:            "file": "[[PREFIX]]/cfg.cppm",
// CHECK-NEXT:       "module-version": "target",
// CHECK-NEXT:       "machine": "program",
// CHECK-NEXT:       "needed": true,
// CHECK-NEXT:       "provides": "cfg",
// CHECK-NEXT:       "requires": ["util"],
// CHECK:            "file": "[[PREFIX]]/cfg.cppm",
// CHECK-NEXT:       "module-version": "native",
// CHECK-NEXT:       "machine": "native",
// CHECK-NEXT:       "needed": true,
// CHECK-NEXT:       "provides": "cfg@native",
// CHECK-NEXT:       "requires": ["util@for-native"],
// CHECK:            "file": "[[PREFIX]]/cfg.cppm",
// CHECK-NEXT:       "module-version": "target",
// CHECK-NEXT:       "machine": "native",
// CHECK-NEXT:       "needed": false,
// side.cpp's native import needs cfg's native version for the program.
// CHECK:            "file": "[[PREFIX]]/cfg.cppm",
// CHECK-NEXT:       "module-version": "native",
// CHECK-NEXT:       "machine": "program",
// CHECK-NEXT:       "needed": true,
// CHECK-NEXT:       "provides": "cfg@native-for-program",
// CHECK-NEXT:       "requires": ["util"],
// A non-module unit: only its first compile.
// CHECK:            "file": "[[PREFIX]]/main.cpp",
// CHECK-NEXT:       "module-version": "target",
// CHECK-NEXT:       "machine": "program",
// CHECK-NEXT:       "needed": true,
// CHECK-NEXT:       "requires": ["cfg"],
// CHECK:            "file": "[[PREFIX]]/main.cpp",
// CHECK-NEXT:       "module-version": "native",
// CHECK-NEXT:       "machine": "native",
// CHECK-NEXT:       "needed": false,
// CHECK-NEXT:       "command":
// CHECK:            "file": "[[PREFIX]]/side.cpp",
// CHECK-NEXT:       "module-version": "target",
// CHECK-NEXT:       "machine": "program",
// CHECK-NEXT:       "needed": true,
// CHECK-NEXT:       "requires": ["cfg@native-for-program"],
// CHECK:      {{^    }$}}
// CHECK-NEXT: {{^  ]$}}
// CHECK-NEXT: {{^}$}}

// DEPS: plan.json: \
// DEPS-DAG: [[PREFIX]]/util.cppm
// DEPS-DAG: [[PREFIX]]/cfg.cppm
// DEPS-DAG: [[PREFIX]]/compile_commands.json

// COUNT: 16

// Rules in the order of their outputs.
// P1689:      "primary-output": "{{.*}}/cfg.n.o",
// P1689:      "logical-name": "cfg@native"
// P1689:      "requires": [
// P1689-NEXT: {
// P1689-NEXT: "logical-name": "util@for-native"
// P1689:      "primary-output": "{{.*}}/cfg.nt.o",
// P1689:      "logical-name": "cfg@native-for-program"
// P1689:      "requires": [
// P1689-NEXT: {
// P1689-NEXT: "logical-name": "util"
// P1689:      "primary-output": "{{.*}}/side.o",
// P1689-NEXT: "requires": [
// P1689-NEXT: {
// P1689-NEXT: "logical-name": "cfg@native-for-program"
// P1689:      "primary-output": "{{.*}}/util.fn.o",
// P1689:      "logical-name": "util@for-native"
// P1689-NOT:  "requires"
// P1689:      "primary-output": "{{.*}}/util.n.o",
// P1689:      "logical-name": "util@native"
// P1689-NOT:  "requires"

// DEPFILE: plan/{{[0-9a-f]+}}.json

// MARKER:      gcpp empty module
// MARKER-NEXT: module cfg
// MARKER-NEXT: versions native target
// MARKER-NEXT: provides cfg@for-native

// EMPTY: fatal error: module file 'cfg.fn.pcm' is empty: the plan needs no compile of 'cfg@for-native'; module 'cfg' has both versions

// EMPTY-45: error: module 'util' has no native version; it has only the target version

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

//--- side.cpp
native import cfg;

//--- use.cpp
import cfg;

//--- use-util.cpp
import util;

//--- cdb.json.in
[
{ "directory": "DIR", "file": "DIR/util.cppm",
  "arguments": ["CLANG", "-std=c++26", "-freflection", "-ftoken-injection", "-fdecorators", "-c", "DIR/util.cppm", "-o", "DIR/util.o"] },
{ "directory": "DIR", "file": "DIR/cfg.cppm",
  "arguments": ["CLANG", "-std=c++26", "-freflection", "-ftoken-injection", "-fdecorators", "-c", "DIR/cfg.cppm", "-o", "DIR/cfg.o"] },
{ "directory": "DIR", "file": "DIR/main.cpp",
  "arguments": ["CLANG", "-std=c++26", "-freflection", "-ftoken-injection", "-fdecorators", "-c", "DIR/main.cpp", "-o", "DIR/main.o"] },
{ "directory": "DIR", "file": "DIR/side.cpp",
  "arguments": ["CLANG", "-std=c++26", "-freflection", "-ftoken-injection", "-fdecorators", "-c", "DIR/side.cpp", "-o", "DIR/side.o"] },
{ "directory": "DIR", "file": "DIR/cfg.cppm",
  "arguments": ["CLANG", "-fnative-machine", "-std=c++26", "-freflection", "-ftoken-injection", "-fdecorators", "-c", "DIR/cfg.cppm", "-o", "DIR/ignored.o"] }
]

//--- cdb2.json.in
[
{ "directory": "DIR", "file": "DIR/util.cppm", "output": "DIR/util.n.o",
  "arguments": ["CLANG", "-fmodule-version=native", "-fnative-machine", "-std=c++26", "-freflection", "-ftoken-injection", "-fdecorators", "-fgcpp-plan=DIR/plan", "-c", "DIR/util.cppm", "-o", "DIR/util.n.o"] },
{ "directory": "DIR", "file": "DIR/util.cppm", "output": "DIR/util.fn.o",
  "arguments": ["CLANG", "-fnative-machine", "-std=c++26", "-freflection", "-ftoken-injection", "-fdecorators", "-fgcpp-plan=DIR/plan", "-c", "DIR/util.cppm", "-o", "DIR/util.fn.o"] },
{ "directory": "DIR", "file": "DIR/cfg.cppm", "output": "DIR/cfg.n.o",
  "arguments": ["CLANG", "-fmodule-version=native", "-fnative-machine", "-std=c++26", "-freflection", "-ftoken-injection", "-fdecorators", "-fgcpp-plan=DIR/plan", "-c", "DIR/cfg.cppm", "-o", "DIR/cfg.n.o"] },
{ "directory": "DIR", "file": "DIR/cfg.cppm", "output": "DIR/cfg.nt.o",
  "arguments": ["CLANG", "-fmodule-version=native", "-std=c++26", "-freflection", "-ftoken-injection", "-fdecorators", "-fgcpp-plan=DIR/plan", "-c", "DIR/cfg.cppm", "-o", "DIR/cfg.nt.o"] },
{ "directory": "DIR", "file": "DIR/side.cpp", "output": "DIR/side.o",
  "arguments": ["CLANG", "-std=c++26", "-freflection", "-ftoken-injection", "-fdecorators", "-c", "DIR/side.cpp", "-o", "DIR/side.o"] }
]
