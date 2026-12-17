// The body set_body gives a declaration, and the initializer set_initializer
// gives one, are at that declaration: their tokens are spelled in the
// decorator (inside the set_body call, which is not a macro call) and expanded
// at the declaration, so the declaration's range ends after it begins (tools
// such as clangd find the declaration from its name).

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -ast-dump=json -Xclang -ast-dump-filter=withbody %s | FileCheck --check-prefix=BODY %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -ast-dump=json -Xclang -ast-dump-filter=withinit %s | FileCheck --check-prefix=INIT %s

#include <meta>

consteval std::meta::decorator_result body(std::meta::info f) {
  std::meta::set_body(f, ^^{ { return 1; } });
  return std::meta::keep();
}
consteval std::meta::decorator_result init(std::meta::info v) {
  std::meta::set_initializer(v, ^^{ = 2 });
  return std::meta::keep();
}

@body int withbody(int);
// BODY: "kind": "FunctionDecl"
// BODY: "end": {
// BODY-NEXT: "spellingLoc": {
// BODY: "line": [[@LINE-12]],
// BODY: "expansionLoc": {
// BODY-NEXT: "offset": {{[0-9]+}},
// BODY-NEXT: "line": [[@LINE-7]],

@init int withinit;
// INIT: "kind": "VarDecl"
// INIT: "end": {
// INIT-NEXT: "spellingLoc": {
// INIT: "line": [[@LINE-17]],
// INIT: "expansionLoc": {
// INIT-NEXT: "offset": {{[0-9]+}},
// INIT-NEXT: "line": [[@LINE-7]],
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -ast-dump=json -Xclang -ast-dump-filter=withbody %s | FileCheck --check-prefix=BODY %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -ast-dump=json -Xclang -ast-dump-filter=withinit %s | FileCheck --check-prefix=INIT %s
