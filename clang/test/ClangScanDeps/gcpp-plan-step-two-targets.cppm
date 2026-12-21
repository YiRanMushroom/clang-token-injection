// Spec 4.6: a native-machine compile that imports a module of its own target
// with a native version reads that module's file and loads its step library.
// Two targets may each compile the same module source: each target's importer
// reads its own target's module file and step library of it. A target that
// imports a module another target compiles reads that target's module file.

// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: sed -e "s|DIR|%/t|g" -e "s|CLANG|%clang|g" %t/cdb.json.in > %t/compile_commands.json
// RUN: sed -e "s|DIR|%/t|g" %t/targets.json.in > %t/targets.json
// RUN: clang-scan-deps -format=gcpp-plan -compilation-database=%t/compile_commands.json \
// RUN:   -gcpp-targets=%t/targets.json -gcpp-dir=%t/g
// RUN: FileCheck %s -DPREFIX=%/t < %t/g/plan.json

// CHECK:            "provides": "twice@native",
// CHECK-NEXT:       "requires": ["up@for-native"],
// CHECK-NEXT:       "command": [{{.*}}"-fmodule-file=up@for-native=[[PREFIX]]/one/up.fn.pcm", "-fnative-macro-lib=[[PREFIX]]/g/native/libone.up.step.so"{{.*}}],
// CHECK:            "provides": "left@native",
// CHECK-NEXT:       "requires": ["up@for-native"],
// CHECK-NEXT:       "command": [{{.*}}"-fmodule-file=up@for-native=[[PREFIX]]/two/up.fn.pcm", "-fnative-macro-lib=[[PREFIX]]/g/native/libtwo.up.step.so"{{.*}}],
// CHECK:            "provides": "right@native",
// CHECK-NEXT:       "requires": ["up@for-native"],
// CHECK-NEXT:       "command": [{{.*}}"-fmodule-file=up@for-native=[[PREFIX]]/one/up.fn.pcm"{{.*}}],

//--- up.cppm
native target module;
export native target module up;
export int answer() { return 42; }

//--- twice.cppm
native target module;
export native target module twice;
import up;
export int twice() { return 2 * answer(); }

//--- left.cppm
native target module;
export native target module left;
import up;
export int left() { return answer() - 1; }

//--- right.cppm
native target module;
export native target module right;
import up;
export int right() { return answer() + 1; }

//--- cdb.json.in
[
{ "directory": "DIR", "file": "DIR/up.cppm", "output": "DIR/one/up.o",
  "arguments": ["CLANG", "-std=c++26", "-freflection", "-ftoken-injection", "-c", "DIR/up.cppm", "-o", "DIR/one/up.o"] },
{ "directory": "DIR", "file": "DIR/twice.cppm", "output": "DIR/one/twice.o",
  "arguments": ["CLANG", "-std=c++26", "-freflection", "-ftoken-injection", "-c", "DIR/twice.cppm", "-o", "DIR/one/twice.o"] },
{ "directory": "DIR", "file": "DIR/up.cppm", "output": "DIR/two/up.o",
  "arguments": ["CLANG", "-std=c++26", "-freflection", "-ftoken-injection", "-c", "DIR/up.cppm", "-o", "DIR/two/up.o"] },
{ "directory": "DIR", "file": "DIR/left.cppm", "output": "DIR/two/left.o",
  "arguments": ["CLANG", "-std=c++26", "-freflection", "-ftoken-injection", "-c", "DIR/left.cppm", "-o", "DIR/two/left.o"] },
{ "directory": "DIR", "file": "DIR/right.cppm", "output": "DIR/three/right.o",
  "arguments": ["CLANG", "-std=c++26", "-freflection", "-ftoken-injection", "-c", "DIR/right.cppm", "-o", "DIR/three/right.o"] }
]

//--- targets.json.in
{ "version": 1, "targets": [
  { "name": "one", "kind": "static",
    "sources": [ { "file": "DIR/up.cppm", "object": "DIR/one/up.o" },
                 { "file": "DIR/twice.cppm", "object": "DIR/one/twice.o" } ],
    "links": [], "link": [], "file": "DIR/libone.a",
    "native-compile-options": [], "native-link": [], "native-link-options": [],
    "imported-modules": [] },
  { "name": "two", "kind": "static",
    "sources": [ { "file": "DIR/up.cppm", "object": "DIR/two/up.o" },
                 { "file": "DIR/left.cppm", "object": "DIR/two/left.o" } ],
    "links": [], "link": [], "file": "DIR/libtwo.a",
    "native-compile-options": [], "native-link": [], "native-link-options": [],
    "imported-modules": [] },
  { "name": "three", "kind": "static",
    "sources": [ { "file": "DIR/right.cppm", "object": "DIR/three/right.o" } ],
    "links": ["one"], "link": [], "file": "DIR/libthree.a",
    "native-compile-options": [], "native-link": [], "native-link-options": [],
    "imported-modules": [] }
] }
