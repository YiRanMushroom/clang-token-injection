// recon/spec/behavior.md 4.6: for native code for Windows, a DLL named in
// native-link (an imported shared library's runtime file, which the CMake
// package names beside its import library) is not linked: its directory is a
// -fnative-library-dir= of the compiles that load the native library, as is
// the directory of the import library and of each -L. An empty item (a
// generator expression that gave nothing) is no item.
// UNSUPPORTED: system-windows

// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: sed -e "s|DIR|%/t|g" -e "s|CLANG|%clang|g" %t/cdb.json.in > %t/compile_commands.json
// RUN: sed -e "s|DIR|%/t|g" %t/targets.json.in > %t/targets.json
// RUN: clang-scan-deps -format=gcpp-plan -compilation-database=%t/compile_commands.json \
// RUN:   -gcpp-targets=%t/targets.json -gcpp-dir=%t/g
// RUN: FileCheck %s --check-prefix=LOAD -DPREFIX=%/t < %t/g/plan.json
// RUN: FileCheck %s --check-prefix=LINK -DPREFIX=%/t < %t/g/plan.json

// The compiles that load lib's native library find the DLLs in these
// directories.
// LOAD:      "name": "app",
// LOAD-NEXT: "load": ["-fnative-macro-lib=[[PREFIX]]/g/native/lib.native.dll", "-fnative-module-dir=[[PREFIX]]/g/native-modules", "-fnative-library-dir=[[PREFIX]]/g/native", "-fnative-library-dir=[[PREFIX]]/pkg/lib", "-fnative-library-dir=[[PREFIX]]/pkg/bin", "-fnative-library-dir=[[PREFIX]]/other"]

// lib's native library links the import library, not the DLL.
// LINK: "command": [{{.*}}"-shared", "[[PREFIX]]/n.n.o", "[[PREFIX]]/pkg/lib/libmathc.dll.a", "-L[[PREFIX]]/other", "-lzed", {{.*}}"-o", "[[PREFIX]]/g/native/lib.native.dll"]

//--- n.cppm
native target module;
export native target module n;
export int answer() { return 42; }

//--- m.cpp
import n;
int main() {}

//--- cdb.json.in
[
{ "directory": "DIR", "file": "DIR/n.cppm", "output": "DIR/n.o",
  "arguments": ["CLANG", "--target=x86_64-w64-windows-gnu", "-fnative-target=x86_64-w64-windows-gnu", "-std=c++26", "-freflection", "-ftoken-injection", "-c", "DIR/n.cppm", "-o", "DIR/n.o"] },
{ "directory": "DIR", "file": "DIR/m.cpp", "output": "DIR/m.o",
  "arguments": ["CLANG", "--target=x86_64-w64-windows-gnu", "-fnative-target=x86_64-w64-windows-gnu", "-std=c++26", "-freflection", "-ftoken-injection", "@DIR/g/load/app.rsp", "-c", "DIR/m.cpp", "-o", "DIR/m.o"] }
]

//--- targets.json.in
{ "version": 1, "targets": [
  { "name": "lib", "kind": "static",
    "sources": [ { "file": "DIR/n.cppm", "object": "DIR/n.o" } ],
    "links": [], "link": [], "file": "DIR/liblib.a",
    "native-compile-options": [],
    "native-link": ["DIR/pkg/lib/libmathc.dll.a", "DIR/pkg/bin/mathc.dll", "", "-LDIR/other", "-lzed"],
    "native-link-options": [], "imported-modules": [] },
  { "name": "app", "kind": "executable",
    "sources": [ { "file": "DIR/m.cpp", "object": "DIR/m.o" } ],
    "links": ["lib"], "link": [], "file": "DIR/app.exe",
    "native-compile-options": [], "native-link": [], "native-link-options": [],
    "imported-modules": [] }
] }
