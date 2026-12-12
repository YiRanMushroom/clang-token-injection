// recon/spec/behavior.md 16a, example 1: block expressions, tail expressions,
// values of if and switch; return as an expression.

// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fsyntax-only -verify %s

void log(int);
constexpr int a = ({ int x = 2; x * 21 });                      // OK: 42, at namespace scope
static_assert(a == 42);
int f(int c) {
  int v = ({
    if (c > 0) { c * 2 } else if (c < 0) { -c } else { 0 }       // the if is the tail: the block's value
  });
  double d = ({
    switch (c) {
      case 1: 1.5
      case 2: { int t = c * c; t }                                // int and double: the type is double
      case 3: log(c);                                             // no tail: falls through to case 4
      case 4: 4.0
      default: 0
    }
  });
  int r = ({ if (c > 9) { c } else { return -1 } });             // OK: the else branch returns from f
  int q = c ? c : return 0;                                       // OK: like `c ? c : throw 0`
  int w = ({ if (c) { 1 } });                                    // expected-error {{an 'if' with a value needs an 'else'}}
  int u = ({ if (c) { 1; } else { 2; } });                       // expected-error {{cannot initialize a variable of type 'int' with an rvalue of type 'void'}} expected-warning 2 {{expression result unused}}
  return v;
}

// The same, evaluated.
constexpr void note(int) {}
constexpr double g(int c) {
  int v = ({
    if (c > 0) { c * 2 } else if (c < 0) { -c } else { 0 }
  });
  double d = ({
    switch (c) {
      case 1: 1.5
      case 2: { int t = c * c; t }
      case 3: note(c);
      case 4: 4.0
      default: 0
    }
  });
  static_assert(__is_same(decltype(d), double));
  int r = ({ if (c > 9) { c } else { return -1 } });
  int q = c > 20 ? c : return v + d;
  return q;
}
static_assert(g(1) == -1 && g(-5) == -1);            // the else branch returned
static_assert(g(10) == 20 + 0 && g(30) == 30);       // v + d; q
constexpr double h(int c) {
  return ({
    switch (c) {
      case 1: 1.5
      case 2: { int t = c * c; t }
      case 3: note(c);
      case 4: 4.0
      default: 0
    }
  });
}
static_assert(h(1) == 1.5 && h(2) == 4.0 && h(3) == 4.0 && h(4) == 4.0 && h(7) == 0.0);
static_assert(__is_same(decltype(({ switch (1) { case 1: 1.5 default: 0 } })), double));
