// The versions of gcpp modules in the P1689 output (recon/spec/behavior.md
// 4.5): with -fgcpp-bmi-dir, each compile provides the versions of its unit
// that the project needs, under logical names with a version suffix, and
// writes <object>.gcpp-provides for the driver.
// UNSUPPORTED: system-windows

// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: sed -e "s|DIR|%/t|g" -e "s|CLANG|%clang|g" %t/cdb.json.in > %t/compile_commands.json
// RUN: clang-scan-deps -format=p1689 \
// RUN:   -compilation-database %t/compile_commands.json > %t/out.json
// RUN: FileCheck %s -DPREFIX=%/t < %t/out.json
// RUN: FileCheck %s --check-prefix=MAIN-SIDE -DPREFIX=%/t < %t/main.o.gcpp-provides
// RUN: FileCheck %s --check-prefix=GEO-SIDE < %t/geo.o.gcpp-provides
// RUN: FileCheck %s --check-prefix=TWIN-GEO-SIDE < %t/twin/geo.o.gcpp-provides
// RUN: FileCheck %s --check-prefix=TWIN-IMPL-SIDE < %t/twin/impl.o.gcpp-provides
// RUN: FileCheck %s --check-prefix=TWIN-MAIN-SIDE --allow-empty < %t/twin/main.o.gcpp-provides
// RUN: FileCheck %s --check-prefix=TWIN-PLAIN-SIDE < %t/twin/plain.o.gcpp-provides

// A second run is served by the scan cache.
// RUN: clang-scan-deps -format=p1689 \
// RUN:   -compilation-database %t/compile_commands.json > %t/out2.json
// RUN: diff %t/out.json %t/out2.json

// CHECK:      "primary-output": "[[PREFIX]]/geo.o",
// CHECK-NEXT: "provides": [
// CHECK-NEXT: {
// CHECK-NEXT: "compiled-module-path": "[[PREFIX]]/bmi/geo.pcm",
// CHECK-NEXT: "is-interface": true,
// CHECK-NEXT: "logical-name": "geo",
// CHECK-NEXT: "source-path": "[[PREFIX]]/geo.cppm"
// CHECK-NEXT: }
// CHECK-NEXT: ],
// CHECK-NEXT: "requires": [
// CHECK-NEXT: {
// CHECK-NEXT: "logical-name": "std",
// CHECK-NEXT: "source-path": "[[PREFIX]]/stdm.cppm"
// CHECK-NEXT: }
// CHECK-NEXT: ]
// CHECK-NEXT: },
// The native implementation unit is not in the target version.
// CHECK-NEXT: {
// CHECK-NEXT: "primary-output": "[[PREFIX]]/impl.o"
// CHECK-NEXT: },
// CHECK-NEXT: {
// CHECK-NEXT: "primary-output": "[[PREFIX]]/main.o",
// CHECK-NEXT: "requires": [
// CHECK-NEXT: {
// CHECK-NEXT: "logical-name": "geo"
// CHECK-NEXT: },
// CHECK-NEXT: {
// CHECK-NEXT: "logical-name": "plain"
// CHECK-NEXT: }
// CHECK-NEXT: ]
// CHECK-NEXT: },
// CHECK-NEXT: {
// CHECK-NEXT: "primary-output": "[[PREFIX]]/plain.o",
// CHECK-NEXT: "provides": [
// CHECK-NEXT: {
// CHECK-NEXT: "compiled-module-path": "[[PREFIX]]/bmi/plain.pcm",
// CHECK-NEXT: "is-interface": true,
// CHECK-NEXT: "logical-name": "plain",
// CHECK-NEXT: "source-path": "[[PREFIX]]/plain.cppm"
// CHECK-NEXT: }
// CHECK-NEXT: ]
// CHECK-NEXT: },
// A standard library module has no versions: its name is kept in both builds.
// CHECK-NEXT: {
// CHECK-NEXT: "primary-output": "[[PREFIX]]/stdm.o",
// CHECK-NEXT: "provides": [
// CHECK-NEXT: {
// CHECK-NEXT: "is-interface": true,
// CHECK-NEXT: "logical-name": "std",
// CHECK-NEXT: "source-path": "[[PREFIX]]/stdm.cppm"
// CHECK-NEXT: }
// CHECK-NEXT: ]
// CHECK-NEXT: },
// The native build: the native version, compiled for the native target.
// CHECK-NEXT: {
// CHECK-NEXT: "primary-output": "[[PREFIX]]/twin/geo.o",
// CHECK-NEXT: "provides": [
// CHECK-NEXT: {
// CHECK-NEXT: "compiled-module-path": "[[PREFIX]]/bmi/geo@native.pcm",
// CHECK-NEXT: "is-interface": true,
// CHECK-NEXT: "logical-name": "geo@native",
// CHECK-NEXT: "source-path": "[[PREFIX]]/geo.cppm"
// CHECK-NEXT: }
// CHECK-NEXT: ],
// CHECK-NEXT: "requires": [
// CHECK-NEXT: {
// CHECK-NEXT: "logical-name": "std",
// CHECK-NEXT: "source-path": "[[PREFIX]]/stdm.cppm"
// CHECK-NEXT: }
// CHECK-NEXT: ]
// CHECK-NEXT: },
// CHECK-NEXT: {
// CHECK-NEXT: "primary-output": "[[PREFIX]]/twin/impl.o",
// CHECK-NEXT: "requires": [
// CHECK-NEXT: {
// CHECK-NEXT: "logical-name": "geo@native"
// CHECK-NEXT: }
// CHECK-NEXT: ]
// CHECK-NEXT: },
// No version of main.cpp is needed natively.
// CHECK-NEXT: {
// CHECK-NEXT: "primary-output": "[[PREFIX]]/twin/main.o"
// CHECK-NEXT: },
// Nor of the target-only module plain: as a unit of a CXX_MODULES file set,
// it provides a module nothing imports (compiled empty).
// CHECK-NEXT: {
// CHECK-NEXT: "primary-output": "[[PREFIX]]/twin/plain.o",
// CHECK-NEXT: "provides": [
// CHECK-NEXT: {
// CHECK-NEXT: "compiled-module-path": "[[PREFIX]]/bmi/plain@none.for-native.pcm",
// CHECK-NEXT: "is-interface": true,
// CHECK-NEXT: "logical-name": "plain@none.for-native",
// CHECK-NEXT: "source-path": "[[PREFIX]]/plain.cppm"
// CHECK-NEXT: }
// CHECK-NEXT: ]
// CHECK-NEXT: },
// CHECK-NEXT: {
// CHECK-NEXT: "primary-output": "[[PREFIX]]/twin/stdm.o",
// CHECK-NEXT: "provides": [
// CHECK-NEXT: {
// CHECK-NEXT: "is-interface": true,
// CHECK-NEXT: "logical-name": "std",
// CHECK-NEXT: "source-path": "[[PREFIX]]/stdm.cppm"
// CHECK-NEXT: }

// MAIN-SIDE: N [[PREFIX]]/bmi/geo@native.pcm
// GEO-SIDE: P geo
// TWIN-GEO-SIDE: P geo@native
// TWIN-IMPL-SIDE: P geo@native.impl{{$}}
// TWIN-MAIN-SIDE-NOT: P
// TWIN-PLAIN-SIDE: P plain@none.for-native{{$}}

//--- geo.cppm
export native target module geo;
import std;
export int area();
//--- stdm.cppm
export module std;
//--- impl.cpp
native module geo;
int helper() { return 1; }
//--- main.cpp
import geo;
import plain;
int main() { return area() + one(); }
//--- plain.cppm
export module plain;
export int one() { return 1; }
//--- cdb.json.in
[
{ "directory": "DIR", "file": "DIR/geo.cppm", "output": "DIR/geo.o",
  "command": "CLANG -std=c++26 -freflection -ftoken-injection -fdecorators -fgcpp-scan-sources=DIR/compile_commands.json -fgcpp-bmi-dir=DIR/bmi -x c++-module -c DIR/geo.cppm -o DIR/geo.o" },
{ "directory": "DIR", "file": "DIR/impl.cpp", "output": "DIR/impl.o",
  "command": "CLANG -std=c++26 -freflection -ftoken-injection -fdecorators -fgcpp-scan-sources=DIR/compile_commands.json -fgcpp-bmi-dir=DIR/bmi -c DIR/impl.cpp -o DIR/impl.o" },
{ "directory": "DIR", "file": "DIR/main.cpp", "output": "DIR/main.o",
  "command": "CLANG -std=c++26 -freflection -ftoken-injection -fdecorators -fgcpp-scan-sources=DIR/compile_commands.json -fgcpp-bmi-dir=DIR/bmi -c DIR/main.cpp -o DIR/main.o" },
{ "directory": "DIR", "file": "DIR/plain.cppm", "output": "DIR/plain.o",
  "command": "CLANG -std=c++26 -freflection -ftoken-injection -fdecorators -fgcpp-scan-sources=DIR/compile_commands.json -fgcpp-bmi-dir=DIR/bmi -x c++-module -c DIR/plain.cppm -o DIR/plain.o" },
{ "directory": "DIR", "file": "DIR/stdm.cppm", "output": "DIR/stdm.o",
  "command": "CLANG -std=c++26 -freflection -ftoken-injection -fdecorators -fgcpp-scan-sources=DIR/compile_commands.json -fgcpp-bmi-dir=DIR/bmi -x c++-module -c DIR/stdm.cppm -o DIR/stdm.o" },
{ "directory": "DIR", "file": "DIR/stdm.cppm", "output": "DIR/twin/stdm.o",
  "command": "CLANG -std=c++26 -freflection -ftoken-injection -fdecorators -fgcpp-native-twin -fgcpp-scan-sources=DIR/compile_commands.json -fgcpp-bmi-dir=DIR/bmi -x c++-module -c DIR/stdm.cppm -o DIR/twin/stdm.o" },
{ "directory": "DIR", "file": "DIR/geo.cppm", "output": "DIR/twin/geo.o",
  "command": "CLANG -std=c++26 -freflection -ftoken-injection -fdecorators -fgcpp-native-twin -fgcpp-scan-sources=DIR/compile_commands.json -fgcpp-bmi-dir=DIR/bmi -x c++-module -c DIR/geo.cppm -o DIR/twin/geo.o" },
{ "directory": "DIR", "file": "DIR/impl.cpp", "output": "DIR/twin/impl.o",
  "command": "CLANG -std=c++26 -freflection -ftoken-injection -fdecorators -fgcpp-native-twin -fgcpp-scan-sources=DIR/compile_commands.json -fgcpp-bmi-dir=DIR/bmi -c DIR/impl.cpp -o DIR/twin/impl.o" },
{ "directory": "DIR", "file": "DIR/main.cpp", "output": "DIR/twin/main.o",
  "command": "CLANG -std=c++26 -freflection -ftoken-injection -fdecorators -fgcpp-native-twin -fgcpp-scan-sources=DIR/compile_commands.json -fgcpp-bmi-dir=DIR/bmi -c DIR/main.cpp -o DIR/twin/main.o" },
{ "directory": "DIR", "file": "DIR/plain.cppm", "output": "DIR/twin/plain.o",
  "command": "CLANG -std=c++26 -freflection -ftoken-injection -fdecorators -fgcpp-native-twin -fgcpp-scan-sources=DIR/compile_commands.json -fgcpp-bmi-dir=DIR/bmi -x c++-module -c DIR/plain.cppm -o DIR/twin/plain.o" }
]
