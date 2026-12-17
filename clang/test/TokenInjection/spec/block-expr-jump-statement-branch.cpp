// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fcxx-exceptions -fexceptions -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fcxx-exceptions -fexceptions -emit-llvm -o /dev/null %s
// expected-no-diagnostics

// Spec 16a: a branch of an if that ends with return, break, continue or
// throw, written as a statement with ';' (or as an expression), gives no value
// and takes the type of the other branches. CodeGen asks whether such a
// ?: is a constant: the return leaves the expression evaluated on its own.
constexpr int t(int c) { return ({ if (c > 0) { 1 } else { throw 1 } }); }
constexpr int ts(int c) { return ({ if (c > 0) { 1 } else { throw 1; } }); }
constexpr int r(int c) { return ({ if (c > 0) { 1 } else { return 7; } }); }
constexpr int rt(int c) { return ({ if (c > 0) { 1 } else { return 7 } }); }
constexpr int rf(int c) { return ({ if (c > 0) { c += 1; return 8; } else { c * 2 } }); }
constexpr int nested(int c) { return ({ if (c > 0) { 1 } else { { c++; return 9; } } }); }
constexpr int brk(int c) {
  int s = 0;
  for (int i = 0; i < 4; ++i)
    s += ({ if (i < c) { i } else { break; } });
  return s;
}
constexpr int cont(int c) {
  int s = 0;
  for (int i = 0; i < 4; ++i)
    s += ({ if (i != c) { i } else { continue; } });
  return s;
}
template <class T> constexpr T tmpl(T c) { return ({ if (c > 0) { c } else { return T(5); } }); }
static_assert(t(1) == 1 && ts(1) == 1);
static_assert(r(1) == 1 && r(0) == 7 && rt(0) == 7);
static_assert(rf(0) == 0 && rf(1) == 8);
static_assert(nested(0) == 9 && nested(1) == 1);
static_assert(brk(2) == 1 && cont(2) == 4);
static_assert(tmpl(3) == 3 && tmpl(0) == 5);
int use(int c) { return r(c) + ts(c) + nested(c); }
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fexperimental-macro-support -fcxx-exceptions -fexceptions -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fexperimental-macro-support -fcxx-exceptions -fexceptions -emit-llvm -o /dev/null %s
