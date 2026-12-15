// Spec 4.6: the plan step reads the database entries as clang-scan-deps does,
// response files expanded (B6): an entry whose -o is only in its response
// file is found by that object.

// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: sed -e "s|DIR|%/t|g" -e "s|CLANG|%clang|g" %t/cdb.json.in > %t/compile_commands.json
// RUN: sed -e "s|DIR|%/t|g" %t/args.rsp.in > %t/args.rsp
// RUN: sed -e "s|DIR|%/t|g" %t/targets.json.in > %t/targets.json
// RUN: clang-scan-deps -format=gcpp-plan -compilation-database=%t/compile_commands.json \
// RUN:   -gcpp-targets=%t/targets.json -gcpp-dir=%t/g
// RUN: FileCheck %s < %t/g/plan.json
// CHECK: "provides": "cfg@native",

//--- cfg.cppm
native target module;
export native target module cfg;
export int answer() { return 42; }

//--- args.rsp.in
-std=c++26 -freflection -ftoken-injection -c DIR/cfg.cppm -o DIR/cfg.o

//--- cdb.json.in
[
{ "directory": "DIR", "file": "DIR/cfg.cppm",
  "arguments": ["CLANG", "@DIR/args.rsp"] }
]

//--- targets.json.in
{ "version": 1, "targets": [
  { "name": "lib", "kind": "static",
    "sources": [ { "object": "DIR/cfg.o" } ],
    "links": [], "link": [], "file": "DIR/liblib.a",
    "native-compile-options": [], "native-link": [], "native-link-options": [],
    "imported-modules": [] }
] }
