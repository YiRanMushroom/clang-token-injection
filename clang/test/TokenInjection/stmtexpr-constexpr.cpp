// Statement expressions in constant evaluation (T2-STMTEXPR): locals of a
// statement expression outside a constexpr function, and destructors of its
// variables (FIX-BC-STMTEXPR-DTOR: the bytecode interpreter did not run them
// when the last statement is an expression). Results match the GCC fork.
//
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fexperimental-new-constant-interpreter -fti-splice-stress -fsyntax-only -verify %s
// expected-no-diagnostics

template<int N> struct I { static constexpr int value = N; };
struct S { int id; constexpr S(int i) : id(i) {} constexpr ~S() {} };

// Locals of a statement expression evaluated outside a constexpr function.
void outside() {
  static_assert(({ int n = 3; n * 2; }) == 6);
  constexpr int c = ({ int n = 4; n + 1; });
  static_assert(c == 5);
  static_assert(I<({ int n = 3; n * 2; })>::value == 6);
  static_assert(({ S s(2); s.id; }) == 2);
  static_assert(({ 5; }) == 5);
}
constexpr int g() { return ({ int n = 3; n * 2; }); }
static_assert(g() == 6);

// Destructors of the statement expression variables run after the value is
// computed, in reverse order, also on a jump out.
struct D { int *p; constexpr ~D() { ++*p; } };
constexpr int t1() { int n = 0; int v = ({ D d{&n}; 5; }); return n * 10 + v; }
static_assert(t1() == 15);
constexpr int t2() { int n = 0; int v = ({ D d{&n}; D e{&n}; n + 7; }); return n * 10 + v; }
static_assert(t2() == 27);
constexpr int t3(bool b) {
  int n = 0;
  for (int i = 0; i < 1; ++i) { int v = ({ D d{&n}; if (b) break; 5; }); n += v; }
  return n;
}
static_assert(t3(true) == 1);
static_assert(t3(false) == 6);

// A class-type prvalue result initializes the result object directly (one
// object, destroyed once at the end of the enclosing full-expression); the
// locals do not destroy it early (x == 1). GCC agrees at run time (1011), but
// its constant evaluator destroys the result twice (2011): a GCC bug, see
// recon/clang/gcc-divergences.md.
struct R { int x; int *p; constexpr ~R() { *p += 100; } };
constexpr int t4() {
  int n = 0;
  int v = ({ D d{&n}; R{n + 1, &n}; }).x;
  return n * 10 + v;
}
static_assert(t4() == 1011);

// Order: the destructor sees the value already computed.
constexpr int t5() {
  int n = 0;
  int v = ({ D d{&n}; D e{&n}; n; });
  return v * 10 + n;
}
static_assert(t5() == 2);

// return out of a statement expression (T2-STMTEXPR-RETURN): the operands of
// the enclosing expressions computed so far are dropped, the variables of the
// statement expression and of the enclosing blocks are destroyed (as GCC).
constexpr int r1(int i) { int v = ({ if (i) return -1; 5; }); return v; }
static_assert(r1(0) == 5 && r1(1) == -1);
constexpr int r2(int i) {
  int n = 0;
  { D d{&n}; int v = ({ D e{&n}; if (i) return n - 10; n + 7; }); n += v; }
  return n;
}
static_assert(r2(0) == 9 && r2(1) == -10);
constexpr int r3(int i) { for (;;) { int v = ({ if (i > 2) return i; i + 1; }); i = v; } }
static_assert(r3(0) == 3);
constexpr int add3(int a, int b, int c) { return a + b + c; }
constexpr int r4(int i) { int n = 1; n += add3(n, 10, ({ if (i) return 100 + n; 20; })); return n; }
static_assert(r4(0) == 32 && r4(1) == 101);
struct P { int a, b; };
constexpr P r5(int i) { P p = { 1, ({ if (i) return P{ 7, 8 }; 2; }) }; return p; }
static_assert(r5(0).b == 2 && r5(1).a == 7 && r5(1).b == 8);
constexpr void r6(int &out, int i) { out = 1 + ({ if (i) return; 41; }); }
constexpr int r6t(int i) { int o = 0; r6(o, i); return o; }
static_assert(r6t(0) == 42 && r6t(1) == 0);

// A return before a temporary of the enclosing full-expression is created:
// only the temporaries created so far are destroyed, after the return value
// is computed (the cleanups of a return are those registered when it is
// reached in evaluation order). Values from the GCC fork.
struct T { int *p; int x; constexpr ~T() { *p += 100; } constexpr int get() const { return x; } };
constexpr int add(int a, int b) { return a + b; }
constexpr int e1(int i) {
  int n = 0;
  int v = add(({ if (i) return n; 1; }), T{&n, 2}.get());
  return n * 10 + v;
}
static_assert(e1(0) == 1003 && e1(1) == 0);
constexpr int e2(int i) {
  int n = 0;
  int v = T{&n, 1}.get() + ({ if (i) return n; 1; }) + T{&n, 3}.get();
  return n * 10 + v;
}
static_assert(e2(0) == 2005 && e2(1) == 0);
constexpr int e2n(int i) { int n = 0; [&] { int v = T{&n, 1}.get() + ({ if (i) return 0; 1; }); (void)v; return 0; }(); return n; }
static_assert(e2n(0) == 100 && e2n(1) == 100);
