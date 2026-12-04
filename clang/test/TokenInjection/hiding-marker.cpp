// The hiding marker 'new' before a declarator-id (T2-HIDE), cases beyond the
// converted GCC tests (gcc/token-injection/shadow-new-*.cpp): lambdas
// capturing the hidden name inside a marked initializer (this crashed the GCC
// implementation), function templates, static locals, conflicts with other
// kinds of entities, redeclaration of a marked variable, AST and PCH.
//
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-new-constant-interpreter -fti-splice-stress -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-new-constant-interpreter -ast-dump %s 2>/dev/null | FileCheck %s --check-prefix=AST
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-new-constant-interpreter -emit-pch -o %t.pch %s 2>/dev/null
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fexperimental-new-constant-interpreter -include-pch %t.pch -ast-dump-all /dev/null 2>/dev/null | FileCheck %s --check-prefix=AST

int new g = 1; // expected-error {{'new' can only mark a variable declared in a block scope of a function body}}

// AST: VarDecl {{.*}} c 'int' cinit
// AST: TIHidingAttr {{.*}} Implicit

constexpr int lambda_capture_in_initializer() {
  int c = 1;
  int new c = [&c] { return c + 1; }();   // the earlier c
  int new c = [=] { return c * 10; }();   // implicit capture: the earlier c
  int new c = [&] { return c + 3; }();
  return c;
}
static_assert(lambda_capture_in_initializer() == 23);

constexpr int lambda_body_hides_enclosing() {
  int outer = 5;
  auto f = [&](int k) {
    int new outer = outer + k;  // implicit capture of the enclosing outer
    int new k = k * 2;          // hides the parameter of the lambda
    return outer + k;
  };
  auto g = [x = 3] {
    int new x = x + 1;          // hides the init-capture
    return x;
  };
  return f(1) * 100 + outer * 10 + g();
}
static_assert(lambda_body_hides_enclosing() == 854);

template <typename T> constexpr T tmpl(T v) {
  T new v = v + 1;
  {
    auto new v = [v] { return v * 2; }();
    return v;
  }
}
static_assert(tmpl(3) == 8);
static_assert(tmpl(1L) == 4L);

int static_local() {
  static int s = 1;
  static int new s = s + 1;
  thread_local int new s = s + 1;
  return s;
}

void conflicts(int p) {
  void fn(); // expected-note {{previous definition is here}}
  int new fn = 1; // expected-error {{redefinition of 'fn' as different kind of symbol}}
  int v = 1;
  int new v = v;
  int v = 2; // expected-error {{redefinition of 'v'}} expected-note@-1 {{previous definition is here}}
  int new p = p;
  (void) p;
}

// Inner scope uses after the marked declaration find it; nothing is ambiguous.
constexpr int lookup_after() {
  int a = 1;
  int new a = a + 1;
  int new a = a + 1;
  int sum = 0;
  for (int i = 0; i < a; ++i)
    sum += a;
  return sum;
}
static_assert(lookup_after() == 9);

// Structured bindings: per name, also after ... of a binding pack (checked
// against the GCC fork).
struct T3 { int a, b, c; };
template <typename U> constexpr int bind_pack(U) {
  int a = 100, rest = 5;
  auto [new a, ...new rest] = T3{ a + 1, rest, 3 };   // both read the earlier names
  return a * 100 + (rest + ...);
}
static_assert(bind_pack(0) == 10108);
constexpr int bind_plain() {
  int a = 1, b = 2;
  auto [new a, new b, c] = T3{ b, a, 0 };
  return a * 10 + b + c;
}
static_assert(bind_plain() == 21);

// A marked variable whose initializer expands a function parameter pack.
template <typename... Ts> constexpr int pack_init(Ts... ts) {
  int s = 0;
  for (int new s = (ts + ... + s); s > 0; s = 0) return s;
  return -1;
}
static_assert(pack_init(1, 2, 3) == 6);
