// Sema asks the parser to parse statements in a block at the current point
// of a function (sema::TokenInjectionHandler::ParseInjectedStatements),
// driven by __builtin_ti_test_parse_stmts.

// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fsyntax-only -verify %s -fexperimental-new-constant-interpreter

// A function parameter and an earlier local.
constexpr int params_and_locals(int p) {
  int local = 10;
  __builtin_ti_test_parse_stmts("local += p;");
  return local;
}
static_assert(params_and_locals(5) == 15);

// The innermost declaration of a name is found; declarations of the
// injected block do not leak out.
constexpr int shadowing(int p) {
  int x = 1;
  {
    int x = 2;
    __builtin_ti_test_parse_stmts("p += x; int x = 100; p += x;");
  }
  return p + x;
}
static_assert(shadowing(10) == 113);

// Global names are found; injected code is not in the scope of a local
// declared after the injection point.
constexpr int global_v = 7;
constexpr int globals() {
  int r = 0;
  __builtin_ti_test_parse_stmts("r = global_v;");
  int global_v = 1;
  return r + global_v;
}
static_assert(globals() == 8);

// Injection inside injected code.
constexpr int nested() {
  int r = 0;
  __builtin_ti_test_parse_stmts(R"(r += 1; __builtin_ti_test_parse_stmts("r += 10;");)");
  return r;
}
static_assert(nested() == 11);

// A lambda: names of the enclosing function are captured.
constexpr int in_lambda() {
  int base = 5;
  auto l = [&] {
    int r = 0;
    __builtin_ti_test_parse_stmts("r = base + 1;");
    return r;
  };
  return l();
}
static_assert(in_lambda() == 6);

// return, also deducing the return type, and break/continue in the loop
// around the injection point.
auto deduced(int x) {
  __builtin_ti_test_parse_stmts("if (x) return 1;");
  return 2;
}
static_assert(__is_same(decltype(deduced(0)), int));

int loops() {
  int n = 0;
  for (int i = 0; i < 10; ++i) {
    __builtin_ti_test_parse_stmts("if (i == 5) break; if (i % 2) continue;");
    ++n;
  }
  switch (n) {
  case 0:
    __builtin_ti_test_parse_stmts("break;");
  default:
    break;
  }
  return n;
}

void no_loop() {
  __builtin_ti_test_parse_stmts("break;"); // expected-error {{'break' statement not in loop or switch statement}}
}

// Errors are reported at the injected token.
void errors() {
  __builtin_ti_test_parse_stmts("int x = undeclared_name;"); // expected-error {{use of undeclared identifier 'undeclared_name'}}
  __builtin_ti_test_parse_stmts("int y = ;"); // expected-error {{expected expression}}
  __builtin_ti_test_parse_stmts("int z = 1 }; int w = 2;"); // expected-error {{expected ';' at end of declaration}} expected-error {{extraneous closing brace ('}')}}
  __builtin_ti_test_parse_stmts("int u = 1;"); // a later injection is unaffected
}

// Outside a function body, and in templates, the hook is refused.
int not_in_function = (__builtin_ti_test_parse_stmts(";"), 0); // expected-error {{token injection test hook: statements can only be parsed in a function body}}

template <class T> void in_template() {
  __builtin_ti_test_parse_stmts(";"); // expected-error {{token injection test hook: the parse hooks cannot be used in templates}}
}
