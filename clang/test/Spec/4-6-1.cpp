// recon/spec/behavior.md 4.6, example 1 and the commands after it: a program
// of three files built without a build system. The plan step says which
// compiles native code needs; they and the native library's link are run as
// plan.json gives them; the program's compiles get the target's load
// arguments, and the static_assert in main.cpp runs natively.

// REQUIRES: cxx-stdlib-run, plugins, system-linux
// DEFINE: %{F} = %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators
// DEFINE: %{L} = -fnative-macro-lib=%t/b/gcpp/native/libapp.native.so -fnative-module-dir=%t/b/gcpp/native-modules
// RUN: rm -rf %t && split-file %s %t && mkdir %t/b
// RUN: sed -e "s|SRC|%/t/src|g" -e "s|BLD|%/t/b|g" -e "s|CLANG|%clang|g" -e "s|STDLIB|%{cxx-stdlib}|g" \
// RUN:   %t/cdb.json.in > %t/b/compile_commands.json
// RUN: sed -e "s|SRC|%/t/src|g" -e "s|BLD|%/t/b|g" %t/targets.json.in > %t/b/targets.json
// RUN: clang-scan-deps -format=gcpp-plan -compilation-database=%t/b/compile_commands.json \
// RUN:   -gcpp-targets=%t/b/targets.json -gcpp-dir=%t/b/gcpp
// RUN: FileCheck %s -DS=%/t/src -DB=%/t/b < %t/b/gcpp/plan.json

// Three entries per unit: target/program, native/native, target/native.
// Needed on the native machine: cfg@native (second compile), and
// util@for-native (third compile, because cfg's native version imports util).
// CHECK:      "compiles": [
// CHECK:      "file": "[[S]]/util.cppm",
// CHECK-NEXT: "module-version": "target",
// CHECK-NEXT: "machine": "program",
// CHECK-NEXT: "needed": true,
// CHECK-NEXT: "provides": "util",
// CHECK:      "file": "[[S]]/util.cppm",
// CHECK-NEXT: "module-version": "native",
// CHECK-NEXT: "machine": "native",
// CHECK-NEXT: "needed": false
// CHECK:      "file": "[[S]]/util.cppm",
// CHECK-NEXT: "module-version": "target",
// CHECK-NEXT: "machine": "native",
// CHECK-NEXT: "needed": true,
// CHECK-NEXT: "provides": "util@for-native",
// CHECK-NEXT: "requires": [],
// CHECK-NEXT: "command": ["{{[^"]*}}", "-fnative-machine", {{.*}}"-c", "[[S]]/util.cppm", "-o", "[[B]]/util.fn.o", "-fmodule-output=[[B]]/util.fn.pcm", "-MD", "-MF", "[[B]]/util.fn.o.d"],
// CHECK-NEXT: "inputs": ["[[S]]/util.cppm"],
// CHECK-NEXT: "order": [],
// CHECK-NEXT: "outputs": ["[[B]]/util.fn.o", "[[B]]/util.fn.pcm"],
// CHECK-NEXT: "depfile": "[[B]]/util.fn.o.d"
// CHECK:      "file": "[[S]]/cfg.cppm",
// CHECK-NEXT: "module-version": "target",
// CHECK-NEXT: "machine": "program",
// CHECK-NEXT: "needed": true,
// CHECK-NEXT: "provides": "cfg",
// CHECK-NEXT: "requires": ["util"],
// CHECK:      "file": "[[S]]/cfg.cppm",
// CHECK-NEXT: "module-version": "native",
// CHECK-NEXT: "machine": "native",
// CHECK-NEXT: "needed": true,
// CHECK-NEXT: "provides": "cfg@native",
// CHECK-NEXT: "requires": ["util@for-native"],
// CHECK-NEXT: "command": ["{{[^"]*}}", "-fmodule-version=native", "-fnative-machine", {{.*}}"-c", "[[S]]/cfg.cppm", "-o", "[[B]]/cfg.n.o", "-fmodule-output=[[B]]/cfg.n.pcm", "-fnative-module-dir=[[B]]/gcpp/native-modules", "-fmodule-file=util@for-native=[[B]]/util.fn.pcm", "-MD", "-MF", "[[B]]/cfg.n.o.d"],
// CHECK-NEXT: "inputs": ["[[S]]/cfg.cppm", "[[B]]/util.fn.pcm"],
// CHECK-NEXT: "order": [],
// CHECK-NEXT: "outputs": ["[[B]]/cfg.n.o", "[[B]]/cfg.n.pcm"],
// CHECK-NEXT: "depfile": "[[B]]/cfg.n.o.d"
// CHECK:      "file": "[[S]]/cfg.cppm",
// CHECK-NEXT: "module-version": "target",
// CHECK-NEXT: "machine": "native",
// CHECK-NEXT: "needed": false
// CHECK:      "file": "[[S]]/main.cpp",
// CHECK-NEXT: "module-version": "target",
// CHECK-NEXT: "machine": "program",
// CHECK-NEXT: "needed": true,
// CHECK-NEXT: "requires": ["cfg"],
// CHECK:      "file": "[[S]]/main.cpp",
// CHECK-NEXT: "module-version": "native",
// CHECK-NEXT: "machine": "native",
// CHECK-NEXT: "needed": false
// CHECK:      "file": "[[S]]/main.cpp",
// CHECK-NEXT: "module-version": "target",
// CHECK-NEXT: "machine": "native",
// CHECK-NEXT: "needed": false
// CHECK:      "imported": [],
// CHECK-NEXT: "links": [
// CHECK-NEXT: {
// CHECK-NEXT: "target": "app",
// CHECK-NEXT: "kind": "native",
// CHECK-NEXT: "inputs": ["[[B]]/util.fn.o", "[[B]]/cfg.n.o"],
// CHECK-NEXT: "outputs": ["[[B]]/gcpp/native/libapp.native.so"],
// CHECK-NEXT: "command": ["{{[^"]*}}", {{.*}}"-fnative-machine", "-shared", "[[B]]/util.fn.o", "[[B]]/cfg.n.o", "-Wl,-rpath,[[B]]/gcpp/native", "-o", "[[B]]/gcpp/native/libapp.native.so"]
// CHECK:      "targets": [
// CHECK-NEXT: {
// CHECK-NEXT: "name": "app",
// CHECK-NEXT: "load": ["-fnative-macro-lib=[[B]]/gcpp/native/libapp.native.so", "-fnative-module-dir=[[B]]/gcpp/native-modules"]
// CHECK:      "runtime-path": [{{.*}}]
// CHECK-NEXT: }

// plan.json's actions, in order.
// RUN: %clangxx %{F} -fnative-machine -c %t/src/util.cppm -o %t/b/util.fn.o -fmodule-output=%t/b/util.fn.pcm \
// RUN:   -MD -MF %t/b/util.fn.o.d
// RUN: %clangxx %{F} -fmodule-version=native -fnative-machine -c %t/src/cfg.cppm -o %t/b/cfg.n.o \
// RUN:   -fmodule-output=%t/b/cfg.n.pcm -fnative-module-dir=%t/b/gcpp/native-modules \
// RUN:   -fmodule-file=util@for-native=%t/b/util.fn.pcm -MD -MF %t/b/cfg.n.o.d
// RUN: %clangxx %{cxx-stdlib} -fnative-machine -shared %t/b/cfg.n.o %t/b/util.fn.o -Wl,-rpath,%t/b/gcpp/native \
// RUN:   -o %t/b/gcpp/native/libapp.native.so

// The program, after the native side, with app's load arguments.
// RUN: cd %t/src
// RUN: %clangxx %{F} -c util.cppm -fmodule-output=util.pcm -o util.o %{L}
// RUN: %clangxx %{F} -c cfg.cppm -fmodule-output=cfg.pcm -fmodule-file=util=util.pcm -o cfg.o %{L}
// RUN: %clangxx %{F} -c main.cpp -fmodule-file=cfg=cfg.pcm -o main.o %{L}
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators util.o cfg.o main.o -o app
// RUN: ./app

//--- src/util.cppm
// util.cppm: target only; native code imports it too
export module util;
export int twice(int x) { return 2 * x; }

//--- src/cfg.cppm
// cfg.cppm: both versions
native target module;
#include <gtl/native>
export native target module cfg;
import util;                          // in the native version: util compiled for the native machine
@gtl::native_eval int answer() { return twice(21); }

//--- src/main.cpp
// main.cpp
import cfg;
static_assert(answer() == 42);        // runs natively
int main() {}

//--- cdb.json.in
[
{ "directory": "BLD", "file": "SRC/util.cppm", "output": "BLD/util.o",
  "arguments": ["CLANG", "STDLIB", "-std=c++26", "-freflection", "-ftoken-injection", "-fdecorators", "-c", "SRC/util.cppm", "-o", "BLD/util.o"] },
{ "directory": "BLD", "file": "SRC/cfg.cppm", "output": "BLD/cfg.o",
  "arguments": ["CLANG", "STDLIB", "-std=c++26", "-freflection", "-ftoken-injection", "-fdecorators", "-c", "SRC/cfg.cppm", "-o", "BLD/cfg.o"] },
{ "directory": "BLD", "file": "SRC/main.cpp", "output": "BLD/main.o",
  "arguments": ["CLANG", "STDLIB", "-std=c++26", "-freflection", "-ftoken-injection", "-fdecorators", "-c", "SRC/main.cpp", "-o", "BLD/main.o"] }
]

//--- targets.json.in
{ "version": 1, "targets": [
  { "name": "app", "kind": "executable",
    "sources": [ { "file": "SRC/util.cppm", "object": "BLD/util.o" },
                 { "file": "SRC/cfg.cppm", "object": "BLD/cfg.o" },
                 { "file": "SRC/main.cpp", "object": "BLD/main.o" } ],
    "links": [], "link": [], "file": null,
    "native-compile-options": [], "native-link": [], "native-link-options": [],
    "imported-modules": [] }
] }
