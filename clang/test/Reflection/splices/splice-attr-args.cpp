// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter
//
// Splices in attribute arguments (STRESS-ATTR-FN). An argument that names a
// declaration (a DeclArgument in Attr.td: cleanup, diagnose_as_builtin,
// personality) is written as a name and cannot contain a splice (GCC: "cleanup
// argument not an identifier"); an expression argument (malloc's deallocator)
// accepts a splice designating the function (as GCC).

void f(int *);
void g(int);
namespace ns { void h(int *); }
int v;
void dealloc(void *);

void cleanup_args() {
  int a __attribute__((cleanup(f)));
  int b __attribute__((cleanup([: ^^f :]))); // expected-error {{'cleanup' attribute argument 1 names a declaration and cannot contain a splice}}
  [[gnu::cleanup([: ^^f :])]] int c; // expected-error {{'cleanup' attribute argument 1 names a declaration and cannot contain a splice}}
  int d __attribute__((cleanup([: ^^ns :]::h))); // expected-error {{'cleanup' attribute argument 1 names a declaration and cannot contain a splice}}
  int e __attribute__((cleanup(g))); // expected-error {{'cleanup' function 'g' parameter has type 'int' which is incompatible with type 'int *'}}
}

void *bi(void *, const void *, unsigned long)
    __attribute__((diagnose_as_builtin([: ^^f :], 1, 2, 3))); // expected-error {{'diagnose_as_builtin' attribute argument 1 names a declaration and cannot contain a splice}}

void pers() __attribute__((personality([: ^^f :]))); // expected-error {{'personality' attribute argument 1 names a declaration and cannot contain a splice}}

// Not a declaration argument: the splice designates the deallocator.
void *m1(unsigned long) __attribute__((malloc([: ^^dealloc :]))); // expected-warning {{'malloc' attribute ignored because Clang does not yet support this attribute signature}}
void *m2(unsigned long) __attribute__((malloc([: ^^v :]))); // expected-error {{'malloc' argument 'v' is not a function}}
void *m3(unsigned long) __attribute__((malloc(([: ^^dealloc :])))); // expected-error {{'malloc' argument for deallocator is not a function}}
