// RUN: %clang_cc1 -std=c++26 -fsyntax-only -ast-dump %s | FileCheck %s

// The source range of a consteval block covers its body, so that tools that
// select by source range (clangd hover, go to definition) find what is
// inside it.
consteval int f() { return 1; }
consteval {
  int v = f();
  (void)v;
}
// CHECK: ConstevalBlockDecl {{.*}} <col:1, line:10:1> line:7:1
// CHECK-NEXT: CXXOperatorCallExpr {{.*}} <col:1, line:10:1>
