// The token injection AST nodes (T0): InjectedTokensStmt and
// CXXTokenSequenceExpr, built by the test hook __builtin_ti_test_generic0, in
// -ast-dump, -ast-print and after a round trip through a PCH.

// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -ast-dump %s \
// RUN:   | FileCheck %s --check-prefix=DUMP
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -ast-print %s \
// RUN:   | FileCheck %s --check-prefix=PRINT
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -emit-pch -o %t %s
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -include-pch %t \
// RUN:   -ast-dump-all %s | FileCheck %s --check-prefix=DUMP
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -include-pch %t \
// RUN:   -fsyntax-only -verify -DERRORS %s

#ifndef HEADER
#define HEADER

template <int N> void tiNodes(int k) {
  int i = k;
  int arr[2] = {1, 2};
  auto [a, b] = arr;
  __builtin_ti_test_generic0(1, "if (i) break; int x = N + a;", N, i, a);
  (void)__builtin_ti_test_generic0(0, "int y = __interp + 1;", N);
}

int tiLiteral() { return __builtin_ti_test_generic0(0, "a + __interp", 42); }

// DUMP-LABEL: FunctionTemplateDecl {{.*}} tiNodes
// DUMP:      StmtExpr {{.*}} 'void'
// DUMP-NEXT: CompoundStmt
// DUMP-NEXT: InjectedTokensStmt {{.*}} statements tokens='if (i) break; int x = N + a;'
// DUMP-SAME: frame(template-params template-parameter NonTypeTemplateParm {{0x[0-9a-f]+}} 'N' 'int')
// DUMP-SAME: frame(break continue local Var {{0x[0-9a-f]+}} 'i' 'int' structured-binding Binding {{0x[0-9a-f]+}} 'a'
// DUMP:      CXXTokenSequenceExpr {{.*}} 'int' tokens='int y = <annot_primary_expr> + 1;'
// DUMP-NEXT: DeclRefExpr {{.*}} 'int' NonTypeTemplateParm {{0x[0-9a-f]+}} 'N' 'int'
// DUMP-LABEL: FunctionDecl {{.*}} tiLiteral
// DUMP:      CXXTokenSequenceExpr {{.*}} 'int' tokens='a + <annot_primary_expr>'
// DUMP-NEXT: IntegerLiteral {{.*}} 'int' 42

// PRINT: template <int N> void tiNodes(int k) {
// PRINT: if (i) break; int x = N + a;
// PRINT: (void)^^{ int y = $N + 1; };
// PRINT: return ^^{ a + ${ 42 } };

#elif defined(ERRORS)

// The hook's own errors.
void notTemplate() {
  __builtin_ti_test_generic0(1, "x;"); // expected-error {{token injection test hook: generic0(1, ...) is only allowed in a template}}
}
int slots = __builtin_ti_test_generic0(0, "__interp + __interp", 1); // expected-error {{token injection test hook: generic0(0, ...): one argument per __interp}}
int mode = __builtin_ti_test_generic0(2, "x"); // expected-error {{token injection test hook: generic0: mode must be 0 or 1}}

#endif
