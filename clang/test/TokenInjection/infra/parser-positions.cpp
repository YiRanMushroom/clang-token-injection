// The positions FunctionBody, Initializer, MemInitializer and ExpressionList
// of sema::TokenInjectionHandler::ParseInjected, driven by
// __builtin_ti_test_generic4(position, target, "tokens"). The GCC fork parses
// the same grammar for set_body (FunctionBody), set_initializer
// (Initializer) and the initializer of add_base (MemInitializer).

// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fcxx-exceptions -fexceptions -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fcxx-exceptions -fexceptions -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s
// expected-no-diagnostics

#define STATEMENT_SEQ 0
#define MEMBER_SPECIFICATION 1
#define DECLARATION_SEQ 2
#define EXPRESSION 3
#define FUNCTION_BODY 4
#define INITIALIZER 5
#define MEM_INITIALIZER 6
#define EXPRESSION_LIST 7
#define PARSE __builtin_ti_test_generic4

// The earlier positions through the same builtin.
static_assert(PARSE(EXPRESSION, 0, "1 + 2") == 3);
static_assert(PARSE(DECLARATION_SEQ, 0, "constexpr int via_generic = 4;"));
static_assert(via_generic == 4);
// Members are injected into a class that is being defined.
struct Grown {
  static_assert(PARSE(MEMBER_SPECIFICATION, (Grown *)0, "int added = 5;"));
};
static_assert(Grown{}.added == 5);
// Members are added to a complete class (T4-ADD).
struct Done { int v = 2; };
static_assert(PARSE(MEMBER_SPECIFICATION, (Done *)0,
                    "constexpr int get() const { return v + k; } "
                    "static constexpr int k = 4;"));
static_assert(Done{}.get() == 6);
constexpr int stmts() {
  int r = 1;
  PARSE(STATEMENT_SEQ, 0, "r += 1;");
  return r;
}
static_assert(stmts() == 2);

//===--- FunctionBody ----------------------------------------------------===//

// A function at namespace scope: its parameters are visible.
constexpr int twice(int x);
static_assert(PARSE(FUNCTION_BODY, twice, "{ return x * 2; }"));
static_assert(twice(21) == 42);

// The names of the function's namespace.
namespace ns {
constexpr int inner = 7;
constexpr int f();
} // namespace ns
constexpr int top = 5;
static_assert(PARSE(FUNCTION_BODY, ns::f, "{ return inner + top; }"));
static_assert(ns::f() == 12);

// A member function, defined after its class: the members and this.
struct S {
  int m;
  constexpr int get() const;
  int plain();
};
static_assert(PARSE(FUNCTION_BODY, &S::get, "{ return m + this->m; }"));
static_assert(S{4}.get() == 8);

// A constructor with a ctor-initializer.
struct Base {
  int x;
  constexpr Base(int v) : x(v) {}
};
struct D : Base {
  int a, b;
  constexpr D(int v);
};
static_assert(PARSE(FUNCTION_BODY, (D *)0,
                    ": Base(v + 1), a(v), b{2} { a += 10; }"));
static_assert(D(1).x == 2 && D(1).a == 11 && D(1).b == 2);

// A function-try-block.
constexpr int guarded(int x);
static_assert(PARSE(FUNCTION_BODY, guarded,
                    "try { return x; } catch (...) { return -1; }"));
static_assert(guarded(3) == 3);

// From inside a function: the definition does not see the caller's locals
// (parser-positions-errors.cpp), only the function's own context.
int emitted(int);
void define_from_function() {
  int emitted_local = 1;
  (void)emitted_local;
  (void)PARSE(FUNCTION_BODY, emitted, "{ return 3; }");
}

// The definitions reach the ASTConsumer: at once, or with the namespace that
// is being parsed.
// CHECK-DAG: define {{.*}} @_Z7emittedi(
// CHECK-DAG: define {{.*}} @_ZN7open_ns5laterEi(
// CHECK-DAG: define {{.*}} @_ZN1S5plainEv(
namespace open_ns {
int later(int);
static_assert(PARSE(FUNCTION_BODY, later, "{ return 4; }"));
} // namespace open_ns
static_assert(PARSE(FUNCTION_BODY, &S::plain, "{ return m; }"));

//===--- Initializer -----------------------------------------------------===//

extern const int e1, e2, e3;
static_assert(PARSE(INITIALIZER, e1, "= 6 * 7"));
static_assert(PARSE(INITIALIZER, e2, "{ 5 }"));
static_assert(PARSE(INITIALIZER, e3, "(7)"));
static_assert(e1 == 42 && e2 == 5 && e3 == 7);

// A static data member: the names of its class.
struct Scope {
  static constexpr int base = 40;
  static const int k;
};
static_assert(PARSE(INITIALIZER, Scope::k, "= base + 2"));
static_assert(Scope::k == 42);

// A variable of a namespace, from outside it.
namespace nsv {
constexpr int base = 1;
extern const int v;
} // namespace nsv
static_assert(PARSE(INITIALIZER, nsv::v, "= base"));
static_assert(nsv::v == 1);

// No tokens: as a declaration without an initializer (ActOnUninitializedDecl;
// an extern declaration stays a declaration).
// CHECK-DAG: @stays_decl = external {{.*}}i32
extern const int stays_decl;
static_assert(PARSE(INITIALIZER, stays_decl, ""));
int use_stays_decl() { return stays_decl; }

// The initialized variable reaches the ASTConsumer, also after a use.
// CHECK-DAG: @counted = {{.*}} i32 9
extern const int counted;
int use_counted() { return counted; }
static_assert(PARSE(INITIALIZER, counted, "= 9"));

//===--- MemInitializer --------------------------------------------------===//

struct Pt {
  int x, y;
};
static_assert(PARSE(MEM_INITIALIZER, (Pt *)0, "{ 1, 2 }").y == 2);
static_assert(PARSE(MEM_INITIALIZER, (Pt *)0, "(3, 4)").x == 3);
static_assert(PARSE(MEM_INITIALIZER, (int *)0, "()") == 0);

// In a constructor: its parameters and members.
struct M {
  int a;
  Pt p;
  constexpr M(int v) : a(v), p(PARSE(MEM_INITIALIZER, (Pt *)0, "{ v, a + 1 }")) {}
};
static_assert(M(5).p.x == 5 && M(5).p.y == 6);

//===--- ExpressionList --------------------------------------------------===//

static_assert(PARSE(EXPRESSION_LIST, (Pt *)0, "1, 2").y == 2);
static_assert(PARSE(EXPRESSION_LIST, (int *)0, "") == 0);
struct Q {
  Pt p;
  int z;
};
static_assert(PARSE(EXPRESSION_LIST, (Q *)0, "{ 1, 2 }, 3").p.y == 2);
constexpr Pt make(int v) { return PARSE(EXPRESSION_LIST, (Pt *)0, "v, v * 2"); }
static_assert(make(3).y == 6);
