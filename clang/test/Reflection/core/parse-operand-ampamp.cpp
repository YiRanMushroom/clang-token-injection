// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s \
// RUN:   -fexperimental-new-constant-interpreter
// expected-no-diagnostics

// A non-type operand of '^^' followed by '&&', '&' or '*' ends there: those
// tokens are binary operators, not declarator operators.

int v;
namespace ns { int w; }
template <class T> constexpr int vt = 0;
struct S {};

constexpr bool b1 = ^^v == ^^v && true;
constexpr bool b2 = ^^v == ^^v || true;
constexpr bool b3 = ^^ns::w == ^^ns::w && true;
constexpr bool b4 = ^^vt<int> == ^^vt<int> && true;
constexpr bool b5 = ^^v != ^^ns::w && ^^v == ^^v;
static_assert(b1 && b2 && b3 && b4 && b5);
static_assert(^^v == ^^v && ^^ns::w == ^^ns::w);

// Type names still take a declarator.
static_assert(^^S* != ^^S);
static_assert(^^S& != ^^S);
static_assert(^^S&& != ^^S&);
