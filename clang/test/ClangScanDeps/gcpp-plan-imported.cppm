// recon/spec/behavior.md 4.6: a module of an imported library (the target's
// imported-modules) that native code imports is precompiled for the native
// machine (plan.json "imported", <name>@for-native), and the compiles that
// require it, its own imports included, are given its module file.
// UNSUPPORTED: system-windows

// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: sed -e "s|DIR|%/t|g" -e "s|CLANG|%clang|g" %t/cdb.json.in > %t/compile_commands.json
// RUN: sed -e "s|DIR|%/t|g" %t/targets.json.in > %t/targets.json
// RUN: clang-scan-deps -format=gcpp-plan -compilation-database=%t/compile_commands.json \
// RUN:   -gcpp-targets=%t/targets.json -gcpp-dir=%t/g
// RUN: FileCheck %s -DPREFIX=%/t < %t/g/plan.json

// cfg's native version requires ext for the native machine, and gets it.
// CHECK:       "provides": "cfg@native",
// CHECK-NEXT:  "requires": ["ext@for-native"],
// CHECK-NEXT:  "command": [{{.*}}"-fmodule-file=ext@for-native=[[PREFIX]]/g/imported/ext@for-native.pcm"{{.*}}],
// CHECK-NEXT:  "inputs": ["[[PREFIX]]/cfg.cppm", "[[PREFIX]]/g/imported/ext@for-native.pcm"],

// ext, then ext2 (which ext imports), in the order of first requirement.
// CHECK:       "imported": [
// CHECK-NEXT:    {
// CHECK-NEXT:      "name": "ext@for-native",
// CHECK-NEXT:      "source": "[[PREFIX]]/pkg/ext.cppm",
// CHECK-NEXT:      "requires": ["ext2@for-native"],
// CHECK-NEXT:      "command": [{{.*}}"--precompile", "-x", "c++-module", "[[PREFIX]]/pkg/ext.cppm", "-o", "[[PREFIX]]/g/imported/ext@for-native.pcm", "-fmodule-file=ext2@for-native=[[PREFIX]]/g/imported/ext2@for-native.pcm"{{.*}}],
// CHECK-NEXT:      "inputs": ["[[PREFIX]]/pkg/ext.cppm", "[[PREFIX]]/g/imported/ext2@for-native.pcm"],
// CHECK:           "name": "ext2@for-native",
// CHECK-NEXT:      "source": "[[PREFIX]]/pkg/ext2.cppm",
// CHECK-NEXT:      "requires": [],
// CHECK:         "links": [

//--- pkg/ext2.cppm
export module ext2;
export int one() { return 1; }

//--- pkg/ext.cppm
export module ext;
import ext2;
export int two() { return one() + one(); }

//--- cfg.cppm
native target module;
export native target module cfg;
import ext;
export int answer() { return 40 + two(); }

//--- cdb.json.in
[
{ "directory": "DIR", "file": "DIR/cfg.cppm", "output": "DIR/cfg.o",
  "arguments": ["CLANG", "-std=c++26", "-freflection", "-ftoken-injection", "-c", "DIR/cfg.cppm", "-o", "DIR/cfg.o"] }
]

//--- targets.json.in
{ "version": 1, "targets": [
  { "name": "lib", "kind": "static",
    "sources": [ { "file": "DIR/cfg.cppm", "object": "DIR/cfg.o" } ],
    "links": [], "link": [], "file": "DIR/liblib.a",
    "native-compile-options": [], "native-link": [], "native-link-options": [],
    "imported-modules": [ { "name": "ext", "source": "DIR/pkg/ext.cppm" },
                          { "name": "ext2", "source": "DIR/pkg/ext2.cppm" } ] }
] }
