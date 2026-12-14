// Spec 4.6: a native-machine compile that may load native libraries has them
// in `order`, not in `inputs`: they are built before it, and only those its
// depfile names (the ones it loaded) rerun it.

// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: sed -e "s|DIR|%/t|g" -e "s|CLANG|%clang|g" %t/cdb.json.in > %t/compile_commands.json
// RUN: sed -e "s|DIR|%/t|g" %t/targets.json.in > %t/targets.json
// RUN: clang-scan-deps -format=gcpp-plan -compilation-database=%t/compile_commands.json \
// RUN:   -gcpp-targets=%t/targets.json -gcpp-dir=%t/g
// RUN: FileCheck %s -DPREFIX=%/t < %t/g/plan.json

// lib's native version loads nothing.
// CHECK:            "provides": "cfg@native",
// CHECK:            "inputs": ["[[PREFIX]]/cfg.cppm"],
// CHECK-NEXT:       "order": [],
// CHECK-NEXT:       "outputs":
// app's native version may load lib's native library, which it links.
// CHECK:            "provides": "use@native",
// CHECK-NEXT:       "requires": [],
// 4.6: the interface's own -fnative-module-dir after -fmodule-output, then
// the load arguments of its links (libraries, then the module dir).
// CHECK-NEXT:       "command": [{{.*}}"-fmodule-output=[[PREFIX]]/use.n.pcm", "-fnative-module-dir=[[PREFIX]]/g/native-modules", "-fnative-macro-lib=[[PREFIX]]/g/native/liblib.native.so", "-fnative-module-dir=[[PREFIX]]/g/native-modules", "-MD", {{.*}}],
// CHECK-NEXT:       "inputs": ["[[PREFIX]]/use.cppm"],
// CHECK-NEXT:       "order": ["[[PREFIX]]/g/native/liblib.native.so"],
// CHECK-NEXT:       "outputs": ["[[PREFIX]]/use.n.o", "[[PREFIX]]/use.n.pcm"],
// Links and imported module compiles have no `order`.
// CHECK:        "links": [
// CHECK-NOT:    "order"
// CHECK:        "targets": [

//--- cfg.cppm
native target module;
export native target module cfg;
export int answer() { return 42; }

//--- use.cppm
native target module;
export native target module use;
export int one() { return 1; }

//--- cdb.json.in
[
{ "directory": "DIR", "file": "DIR/cfg.cppm", "output": "DIR/cfg.o",
  "arguments": ["CLANG", "-std=c++26", "-freflection", "-ftoken-injection", "-c", "DIR/cfg.cppm", "-o", "DIR/cfg.o"] },
{ "directory": "DIR", "file": "DIR/use.cppm", "output": "DIR/use.o",
  "arguments": ["CLANG", "-std=c++26", "-freflection", "-ftoken-injection", "-c", "DIR/use.cppm", "-o", "DIR/use.o"] }
]

//--- targets.json.in
{ "version": 1, "targets": [
  { "name": "lib", "kind": "static",
    "sources": [ { "file": "DIR/cfg.cppm", "object": "DIR/cfg.o" } ],
    "links": [], "link": [], "file": "DIR/liblib.a",
    "native-compile-options": [], "native-link": [], "native-link-options": [],
    "imported-modules": [] },
  { "name": "app", "kind": "static",
    "sources": [ { "file": "DIR/use.cppm", "object": "DIR/use.o" } ],
    "links": ["lib"], "link": [], "file": "DIR/libapp.a",
    "native-compile-options": [], "native-link": [], "native-link-options": [],
    "imported-modules": [] }
] }
