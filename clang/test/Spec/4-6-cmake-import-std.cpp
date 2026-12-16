// recon/spec/behavior.md 4.6 with CMake's import std (CXX_MODULE_STD): CMake
// 3.30 and 3.31 compile the standard library's modules in a target of their
// own (__cmake_cxx26), which targets.json lists like any other. Those units
// are the build system's: they get no native version and no compile for the
// native machine. Native code that imports std gets the native machine's own
// std, compiled from the source the standard library's module manifest
// names (here a stand-in, found through -B), as an imported module.

// REQUIRES: cxx-stdlib, system-linux
// RUN: rm -rf %t && split-file %s %t && mkdir %t/b
// RUN: sed -e "s|SRC|%/t/src|g" -e "s|BLD|%/t/b|g" -e "s|CLANG|%clang|g" -e "s|STDLIB|%{cxx-stdlib}|g" \
// RUN:   -e "s|STDB|%/t/stdlib|g" %t/cdb.json.in > %t/b/compile_commands.json
// RUN: sed -e "s|SRC|%/t/src|g" -e "s|BLD|%/t/b|g" %t/targets.json.in > %t/b/targets.json
// RUN: clang-scan-deps -format=gcpp-plan -compilation-database=%t/b/compile_commands.json \
// RUN:   -gcpp-targets=%t/b/targets.json -gcpp-dir=%t/b/gcpp
// RUN: FileCheck %s -DS=%/t/src -DB=%/t/b < %t/b/gcpp/plan.json

// CMake's std units: only the program's compile.
// CHECK:      "file": "[[S]]/std.cppm",
// CHECK-NEXT: "module-version": "target",
// CHECK-NEXT: "machine": "program",
// CHECK-NEXT: "needed": true,
// CHECK-NEXT: "provides": "std",
// CHECK:      "file": "[[S]]/std.cppm",
// CHECK-NEXT: "module-version": "native",
// CHECK-NEXT: "machine": "native",
// CHECK-NEXT: "needed": false
// CHECK:      "file": "[[S]]/std.cppm",
// CHECK-NEXT: "module-version": "target",
// CHECK-NEXT: "machine": "native",
// CHECK-NEXT: "needed": false
// CHECK:      "file": "[[S]]/std.compat.cppm",
// CHECK-NEXT: "module-version": "target",
// CHECK-NEXT: "machine": "program",
// CHECK-NEXT: "needed": true,
// CHECK:      "file": "[[S]]/std.compat.cppm",
// CHECK-NEXT: "module-version": "native",
// CHECK-NEXT: "machine": "native",
// CHECK-NEXT: "needed": false
// CHECK:      "file": "[[S]]/std.compat.cppm",
// CHECK-NEXT: "module-version": "target",
// CHECK-NEXT: "machine": "native",
// CHECK-NEXT: "needed": false
// cfg's native version imports the native machine's std.
// CHECK:      "provides": "cfg@native",
// CHECK-NEXT: "requires": ["std"],
// CHECK-NEXT: "command": [{{.*}}"-fmodule-file=std=[[B]]/gcpp/imported/std@for-native.pcm"
// CHECK:      "imported": [
// CHECK-NEXT: {
// CHECK-NEXT: "name": "std",
// CHECK-NEXT: "source": "[[S]]/std.cppm",
// CHECK-NEXT: "requires": [],
// CHECK-NEXT: "command": ["{{[^"]*}}", "-fnative-machine", {{.*}}"--precompile", "-x", "c++-module", "[[S]]/std.cppm", "-o", "[[B]]/gcpp/imported/std@for-native.pcm"

//--- src/std.cppm
// A stand-in for the standard library's std module.
export module std;
export namespace std {
int answer() { return 42; }
}

//--- src/std.compat.cppm
export module std.compat;
export import std;

//--- src/cfg.cppm
native target module;
#include <gtl/native>
export native target module cfg;
#ifdef __GCPP_NATIVE__
import std;                           // the native machine's std
#endif
@gtl::native_eval int answer() {
#ifdef __GCPP_NATIVE__
  return std::answer();
#else
  return 0;
#endif
}

//--- src/main.cpp
import std;                           // CMake's
import cfg;
static_assert(answer() == 42);
int main() {}

//--- stdlib/libstdc++.modules.json
{ "version": 1, "revision": 1,
  "modules": [ { "logical-name": "std", "source-path": "../src/std.cppm", "is-std-library": true },
               { "logical-name": "std.compat", "source-path": "../src/std.compat.cppm", "is-std-library": true } ] }

//--- cdb.json.in
[
{ "directory": "BLD", "file": "SRC/std.cppm", "output": "BLD/std.o",
  "arguments": ["CLANG", "STDLIB", "-BSTDB", "-std=c++26", "-freflection", "-ftoken-injection", "-fdecorators", "-c", "SRC/std.cppm", "-o", "BLD/std.o"] },
{ "directory": "BLD", "file": "SRC/std.compat.cppm", "output": "BLD/std.compat.o",
  "arguments": ["CLANG", "STDLIB", "-BSTDB", "-std=c++26", "-freflection", "-ftoken-injection", "-fdecorators", "-c", "SRC/std.compat.cppm", "-o", "BLD/std.compat.o"] },
{ "directory": "BLD", "file": "SRC/cfg.cppm", "output": "BLD/cfg.o",
  "arguments": ["CLANG", "STDLIB", "-BSTDB", "-std=c++26", "-freflection", "-ftoken-injection", "-fdecorators", "-c", "SRC/cfg.cppm", "-o", "BLD/cfg.o"] },
{ "directory": "BLD", "file": "SRC/main.cpp", "output": "BLD/main.o",
  "arguments": ["CLANG", "STDLIB", "-BSTDB", "-std=c++26", "-freflection", "-ftoken-injection", "-fdecorators", "-c", "SRC/main.cpp", "-o", "BLD/main.o"] }
]

//--- targets.json.in
{ "version": 1, "targets": [
  { "name": "__cmake_cxx26", "kind": "static",
    "sources": [ { "file": "SRC/std.cppm", "object": "BLD/std.o" },
                 { "file": "SRC/std.compat.cppm", "object": "BLD/std.compat.o" } ],
    "links": [], "link": [], "file": "BLD/lib__cmake_cxx26.a",
    "native-compile-options": [], "native-link": [], "native-link-options": [],
    "imported-modules": [] },
  { "name": "app", "kind": "executable",
    "sources": [ { "file": "SRC/cfg.cppm", "object": "BLD/cfg.o" },
                 { "file": "SRC/main.cpp", "object": "BLD/main.o" } ],
    "links": [], "link": [], "file": null,
    "native-compile-options": [], "native-link": [], "native-link-options": [],
    "imported-modules": [] }
] }
