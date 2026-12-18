// recon/spec/behavior.md 4.6, native code that imports std when the native
// machine is x86_64-pc-windows-msvc (GAP-NATIVE-IMPORT-STD-MSVC): its std
// comes from the MSVC STL's module manifest, modules/modules.json beside the
// STL's include directory (here a stand-in, through VCToolsInstallDir), whose
// "module-sources" are std.ixx and std.compat.ixx; it is compiled for the
// native machine like libc++'s, without the warnings for a module named std
// and its #includes (the STL's interfaces are not in a system directory).

// REQUIRES: system-linux
// RUN: rm -rf %t && split-file %s %t && mkdir %t/b %t/vc/include
// RUN: sed -e "s|SRC|%/t/src|g" -e "s|BLD|%/t/b|g" -e "s|CLANG|%clang|g" %t/cdb.json.in > %t/b/compile_commands.json
// RUN: sed -e "s|SRC|%/t/src|g" -e "s|BLD|%/t/b|g" %t/targets.json.in > %t/b/targets.json
// RUN: env VCToolsInstallDir=%/t/vc clang-scan-deps -format=gcpp-plan -compilation-database=%t/b/compile_commands.json \
// RUN:   -gcpp-targets=%t/b/targets.json -gcpp-dir=%t/b/gcpp
// RUN: FileCheck %s -DS=%/t/src -DB=%/t/b -DV=%/t/vc < %t/b/gcpp/plan.json

// CHECK:      "provides": "cfg@native",
// CHECK-NEXT: "requires": ["std"],
// CHECK-NEXT: "command": [{{.*}}"-fmodule-file=std=[[B]]/gcpp/imported/std@for-native.pcm"
// CHECK:      "imported": [
// CHECK-NEXT: {
// CHECK-NEXT: "name": "std",
// CHECK-NEXT: "source": "[[V]]/modules/std.ixx",
// CHECK-NEXT: "requires": [],
// CHECK-NEXT: "command": ["{{[^"]*}}", {{.*}}"-Wno-reserved-module-identifier", "-Wno-include-angled-in-module-purview", "--precompile", "-x", "c++-module", "[[V]]/modules/std.ixx", "-o", "[[B]]/gcpp/imported/std@for-native.pcm"

//--- vc/modules/modules.json
{
    "version": 1,
    "revision": 0,
    "library": "microsoft/STL",
    "module-sources": [
        "std.ixx",
        "std.compat.ixx"
    ]
}

//--- vc/modules/std.ixx
// A stand-in for the MSVC STL's std module.
export module std;
export namespace std {
int answer() { return 42; }
}

//--- vc/modules/std.compat.ixx
export module std.compat;
export import std;

//--- src/cfg.cppm
native target module;
export native target module cfg;
#ifdef __GCPP_NATIVE__
import std;
#endif
export int answer();

//--- src/main.cpp
import cfg;
int main() {}

//--- cdb.json.in
[
{ "directory": "BLD", "file": "SRC/cfg.cppm", "output": "BLD/cfg.o",
  "arguments": ["CLANG", "--target=x86_64-pc-windows-msvc", "-fnative-target=x86_64-pc-windows-msvc", "-std=c++26", "-freflection", "-ftoken-injection", "-fdecorators", "-c", "SRC/cfg.cppm", "-o", "BLD/cfg.o"] },
{ "directory": "BLD", "file": "SRC/main.cpp", "output": "BLD/main.o",
  "arguments": ["CLANG", "--target=x86_64-pc-windows-msvc", "-fnative-target=x86_64-pc-windows-msvc", "-std=c++26", "-freflection", "-ftoken-injection", "-fdecorators", "-c", "SRC/main.cpp", "-o", "BLD/main.o"] }
]

//--- targets.json.in
{ "version": 1, "targets": [
  { "name": "app", "kind": "executable",
    "sources": [ { "file": "SRC/cfg.cppm", "object": "BLD/cfg.o" },
                 { "file": "SRC/main.cpp", "object": "BLD/main.o" } ],
    "links": [], "link": [], "file": null,
    "native-compile-options": [], "native-link": [], "native-link-options": [],
    "imported-modules": [] }
] }
