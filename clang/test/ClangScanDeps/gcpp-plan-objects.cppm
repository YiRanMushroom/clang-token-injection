// Spec 4.6: a unit of targets.json is its object; its file may be left out.
// Its database entry is the one with that object (its "output", or its -o
// made absolute against its directory), and that file when it is given; no
// such entry is an error naming the object.

// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: sed -e "s|DIR|%/t|g" -e "s|CLANG|%clang|g" %t/cdb.json.in > %t/compile_commands.json
// RUN: sed -e "s|DIR|%/t|g" %t/targets.json.in > %t/targets.json
// RUN: clang-scan-deps -format=gcpp-plan -compilation-database=%t/compile_commands.json \
// RUN:   -gcpp-targets=%t/targets.json -gcpp-dir=%t/g
// RUN: FileCheck %s -DPREFIX=%/t < %t/g/plan.json
// CHECK: "provides": "cfg@native",
// CHECK: "provides": "use@native",

// An object no entry has; an object with another file; a source without an
// object.
// RUN: sed -e "s|DIR|%/t|g" %t/missing.json.in > %t/missing.json
// RUN: sed -e "s|DIR|%/t|g" %t/file.json.in > %t/file.json
// RUN: sed -e "s|DIR|%/t|g" %t/noobj.json.in > %t/noobj.json
// RUN: not clang-scan-deps -format=gcpp-plan -compilation-database=%t/compile_commands.json \
// RUN:   -gcpp-targets=%t/missing.json -gcpp-dir=%t/g2 2>&1 | FileCheck %s --check-prefix=MISSING -DPREFIX=%/t
// MISSING: target 'lib': no entry with object [[PREFIX]]/missing.o in '[[PREFIX]]/compile_commands.json'
// RUN: not clang-scan-deps -format=gcpp-plan -compilation-database=%t/compile_commands.json \
// RUN:   -gcpp-targets=%t/file.json -gcpp-dir=%t/g3 2>&1 | FileCheck %s --check-prefix=FILE -DPREFIX=%/t
// FILE: target 'lib': no entry with object [[PREFIX]]/use.o for [[PREFIX]]/cfg.cppm in
// RUN: not clang-scan-deps -format=gcpp-plan -compilation-database=%t/compile_commands.json \
// RUN:   -gcpp-targets=%t/noobj.json -gcpp-dir=%t/g4 2>&1 | FileCheck %s --check-prefix=NOOBJ
// NOOBJ: target 'lib': a source without "object"

// The paths of targets.json are absolute, and a static or shared target has
// its "file" (B25).
// RUN: sed -e "s|DIR|%/t|g" %t/relative.json.in > %t/relative.json
// RUN: sed -e "s|DIR|%/t|g" %t/nofile.json.in > %t/nofile.json
// RUN: not clang-scan-deps -format=gcpp-plan -compilation-database=%t/compile_commands.json \
// RUN:   -gcpp-targets=%t/relative.json -gcpp-dir=%t/g5 2>&1 | FileCheck %s --check-prefix=RELATIVE
// RELATIVE: target 'lib': a source path is not absolute: 'cfg.o'
// RUN: not clang-scan-deps -format=gcpp-plan -compilation-database=%t/compile_commands.json \
// RUN:   -gcpp-targets=%t/nofile.json -gcpp-dir=%t/g6 2>&1 | FileCheck %s --check-prefix=NOFILE
// NOFILE: target 'lib': a static target without "file"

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
{ "directory": "DIR", "file": "DIR/use.cppm",
  "arguments": ["CLANG", "-std=c++26", "-freflection", "-ftoken-injection", "-c", "use.cppm", "-o", "use.o"] }
]

//--- targets.json.in
{ "version": 1, "targets": [
  { "name": "lib", "kind": "static",
    "sources": [ { "object": "DIR/cfg.o" } ],
    "links": [], "link": [], "file": "DIR/liblib.a",
    "native-compile-options": [], "native-link": [], "native-link-options": [],
    "imported-modules": [] },
  { "name": "app", "kind": "static",
    "sources": [ { "object": "DIR/use.o" } ],
    "links": ["lib"], "link": [], "file": "DIR/libapp.a",
    "native-compile-options": [], "native-link": [], "native-link-options": [],
    "imported-modules": [] }
] }

//--- missing.json.in
{ "version": 1, "targets": [
  { "name": "lib", "kind": "static",
    "sources": [ { "object": "DIR/missing.o" } ],
    "links": [], "link": [], "file": "DIR/liblib.a",
    "native-compile-options": [], "native-link": [], "native-link-options": [],
    "imported-modules": [] }
] }

//--- file.json.in
{ "version": 1, "targets": [
  { "name": "lib", "kind": "static",
    "sources": [ { "file": "DIR/cfg.cppm", "object": "DIR/use.o" } ],
    "links": [], "link": [], "file": "DIR/liblib.a",
    "native-compile-options": [], "native-link": [], "native-link-options": [],
    "imported-modules": [] }
] }

//--- noobj.json.in
{ "version": 1, "targets": [
  { "name": "lib", "kind": "static",
    "sources": [ { "file": "DIR/cfg.cppm" } ],
    "links": [], "link": [], "file": "DIR/liblib.a",
    "native-compile-options": [], "native-link": [], "native-link-options": [],
    "imported-modules": [] }
] }

//--- relative.json.in
{ "version": 1, "targets": [
  { "name": "lib", "kind": "static",
    "sources": [ { "object": "cfg.o" } ],
    "links": [], "link": [], "file": "DIR/liblib.a",
    "native-compile-options": [], "native-link": [], "native-link-options": [],
    "imported-modules": [] }
] }

//--- nofile.json.in
{ "version": 1, "targets": [
  { "name": "lib", "kind": "static",
    "sources": [ { "object": "DIR/cfg.o" } ],
    "links": [], "link": [],
    "native-compile-options": [], "native-link": [], "native-link-options": [],
    "imported-modules": [] }
] }
