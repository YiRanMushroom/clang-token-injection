// Errors in the positions FunctionBody, Initializer, MemInitializer and
// ExpressionList of sema::TokenInjectionHandler::ParseInjected
// (__builtin_ti_test_generic4). A parse with errors gives 0.

// RUN: %clang_cc1 -std=c++26 -fti-test-hooks -fexperimental-new-constant-interpreter -fsyntax-only -verify %s

#define FUNCTION_BODY 4
#define INITIALIZER 5
#define MEM_INITIALIZER 6
#define EXPRESSION_LIST 7
#define PARSE __builtin_ti_test_generic4

static_assert(PARSE(8, 0, "")); // expected-error {{token injection test hook: the position must be an integer constant naming one}}

//===--- FunctionBody ----------------------------------------------------===//

constexpr int defined() { return 1; }
static_assert(PARSE(FUNCTION_BODY, defined, "{ return 2; }")); // expected-error {{token injection test hook: the target must name a function that is not defined and not a template}}

constexpr int no_body();
static_assert(PARSE(FUNCTION_BODY, no_body, "return 1;") == 0); // expected-error {{expected function body after function declarator}}

constexpr int trailing();
static_assert(PARSE(FUNCTION_BODY, trailing, "{ return 1; } 2") == 0); // expected-error {{unexpected token in injected tokens}}

constexpr int bad_stmt();
static_assert(PARSE(FUNCTION_BODY, bad_stmt, "{ return 1 +; }") == 0); // expected-error {{expected expression}}

// The caller's locals are not visible in the body.
int sees_local();
void caller() {
  int local = 1;
  (void)local;
  (void)PARSE(FUNCTION_BODY, sees_local, "{ return local; }"); // expected-error {{use of undeclared identifier 'local'}}
}

static_assert(PARSE(FUNCTION_BODY, 0, "{ }")); // expected-error {{token injection test hook: the target must name a function that is not defined}}

//===--- Initializer -----------------------------------------------------===//

extern const int bad_init;
static_assert(PARSE(INITIALIZER, bad_init, "= ;") == 0); // expected-error {{expected expression}} expected-error {{unexpected token in injected tokens}}

extern const int no_equal;
static_assert(PARSE(INITIALIZER, no_equal, "5") == 0); // expected-error {{expected '=' or '{'}}

constexpr int has_init = 1;
static_assert(PARSE(INITIALIZER, has_init, "= 2")); // expected-error {{token injection test hook: the target must name a variable that is not local and has no initializer}}

extern const int from_function;
void init_caller() {
  int local = 1;
  (void)local;
  (void)PARSE(INITIALIZER, from_function, "= local"); // expected-error {{use of undeclared identifier 'local'}}
}

//===--- MemInitializer --------------------------------------------------===//

struct Pt {
  int x, y;
};
static_assert(PARSE(MEM_INITIALIZER, (Pt *)0, "5").x); // expected-error {{expected '(' or '{'}}
static_assert(PARSE(MEM_INITIALIZER, (Pt *)0, "(1").x); // expected-error {{expected ')'}} expected-note {{to match this '('}}
static_assert(PARSE(MEM_INITIALIZER, (Pt *)0, "{ 1 } 2").x); // expected-error {{unexpected token in injected tokens}}

//===--- ExpressionList --------------------------------------------------===//

static_assert(PARSE(EXPRESSION_LIST, (Pt *)0, "1,, 2").x); // expected-error {{expected expression}}
static_assert(PARSE(EXPRESSION_LIST, (Pt *)0, "1 2").x); // expected-error {{unexpected token in injected tokens}}
