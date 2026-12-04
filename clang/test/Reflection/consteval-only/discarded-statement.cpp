// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s \
// RUN:   -fexperimental-new-constant-interpreter -Wno-unused-value

// An expression of a discarded statement (the substatement of an
// 'if constexpr' that is not selected) is never evaluated: a consteval-only
// value there is not ill-formed and does not make the enclosing function
// immediate. A variable declared there is still checked, as in GCC.

using info = decltype(^^int);

void f1() { if constexpr (false) ^^int; }
void f2() { if constexpr (true) {} else { (void)^^int; } }
void f3() { if constexpr (true) ^^int; } // expected-error {{consteval-only value outside an immediate function context}}

// No escalation: f4 stays a constexpr function callable at run time.
constexpr int f4() { if constexpr (false) ^^int; return 1; }
int x = f4();

void f5() {
  if constexpr (false) {
    info i = ^^int; // expected-error {{'i' is initialized with a consteval-only value but is not declared constexpr}}
    (void)i;
  }
}

// A statement expression: only the selected substatement counts.
void f6() {
  __extension__ auto a = ({ if constexpr (false) ^^int; 42; });
  __extension__ auto b = ({ if constexpr (true) {} else { ^^int; } 42; });
  __extension__ auto c = ({ if constexpr (true) ^^int; 42; }); // expected-error {{'c' is initialized with a consteval-only value but is not declared constexpr}}
  (void)a; (void)b; (void)c;
}

// A discarded-value expression outside a discarded statement is checked.
void f7() {
  ^^int; // expected-error {{consteval-only value outside an immediate function context}}
  (void)^^int; // expected-error {{consteval-only value outside an immediate function context}}
  (^^int, 1); // expected-error {{consteval-only value outside an immediate function context}}
}
