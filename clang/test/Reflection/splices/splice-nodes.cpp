// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -ast-dump -ast-dump-filter use %s | FileCheck %s
// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -ast-print -ast-dump-filter use %s | FileCheck %s --check-prefix=PRINT
// expected-no-diagnostics
//
// SPLICE-WRAP-1: a resolved splice is a transparent node around the
// expression it designates (splice-node-decision.md): evaluation, decltype,
// overload resolution and templates see through it; the AST keeps the
// spelling.

using info = decltype(^^int);
consteval info robj(const int &x) { return __builtin_meta_reflect_object(x); }

const int g = 7;
int x;
struct S { int m; static int sf(int v) { return v; } };
template <class T> constexpr T tf(T t) { return t; }

// decltype of an unparenthesized splice: the type of the entity, object or
// value designated.
static_assert(__is_same(decltype([:^^x:]), int));
static_assert(__is_same(decltype(([:^^x:])), int &));
static_assert(__is_same(decltype([:robj(g):]), const int));
static_assert(__is_same(decltype(([:robj(g):])), const int &));
static_assert(__is_same(decltype([:^^S::sf:]), int(int)));

// Evaluation and overload resolution through the node.
static_assert([:robj(g):] == 7);
static_assert(template [:^^tf:](3) == 3);
static_assert(template [:^^tf:]<long>(4) == 4L);
constexpr int (*pf)(int) = &template [:^^tf:]<int>;
static_assert(pf(5) == 5);
static_assert(&[:^^S::m:] == &S::m);
constexpr S s{6};
static_assert(s.[:^^S::m:] == 6);

// A non-dependent splice in a template body.
template <class T> constexpr T in_template() { return [:robj(g):] + T(1); }
static_assert(in_template<int>() == 8);

void use() {
  [:^^x:] = 1;
  (void)s.[:^^S::m:];
}

// CHECK-LABEL: FunctionDecl {{.*}} use 'void ()'
// CHECK:       BinaryOperator {{.*}} 'int' lvalue '='
// CHECK-NEXT:  CXXSpliceExpr {{.*}} 'int' lvalue
// CHECK:       DeclRefExpr {{.*}} 'int' lvalue Var {{.*}} 'x' 'int'
// CHECK:       CXXMemberSpliceExpr {{.*}} 'const int' lvalue
// CHECK:       MemberExpr {{.*}} .m

// PRINT: [:^^x:] = 1;
// PRINT: (void)s.[:^^S::m:];
