// RUN: %clang_cc1 -std=c++26 -fcxx-exceptions -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fcxx-exceptions -fexperimental-new-constant-interpreter -DCODEGEN \
// RUN:   -triple x86_64-unknown-linux-gnu -emit-llvm -o - %s | FileCheck %s

// The note for an uncaught exception describes a class object by its what()
// (R10C). The what() may be declared in a base class (format_error inherits
// runtime_error::what, as in libstdc++); it is called on the base subobject.
// A speculative evaluation (CodeGen's constant folding) calls no what().

struct exception {
  constexpr virtual const char *what() const noexcept { return "exception"; }
  constexpr virtual ~exception() = default;
};
struct runtime_error : exception {
  const char *m;
  constexpr runtime_error(const char *s) : m(s) {}
  constexpr const char *what() const noexcept override { return m; }
};
struct format_error : runtime_error {
  using runtime_error::runtime_error;
};

// A non-virtual what() of a second base.
struct tag { int t = 0; };
struct plain {
  constexpr const char *what() const { return "plain"; }
};
struct derived_plain : tag, plain {};

constexpr int f() {
  throw format_error("bad format"); // #throwf
  return 0;
}
constexpr int g() {
  throw derived_plain(); // #throwg
  return 0;
}

#ifndef CODEGEN
static_assert(f() == 0); // expected-error {{not an integral constant expression}} expected-note {{in call to 'f(}}
// expected-note@#throwf {{uncaught exception of type 'format_error': 'bad format'}}
static_assert(g() == 0); // expected-error {{not an integral constant expression}} expected-note {{in call to 'g(}}
// expected-note@#throwg {{uncaught exception of type 'derived_plain': 'plain'}}
#else
// CHECK-LABEL: define {{.*}} @_Z3usev(
// CHECK: call {{.*}} @_Z1fv()
// CHECK: call {{.*}} @_Z1gv()
int use() { return f() + g(); }
#endif
