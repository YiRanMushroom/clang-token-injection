// Converted from gcc/testsuite/g++.dg/token-injection/macro-whitespace.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// clang: the GCC test expects no diagnostics; Clang warns at line 27.
// P4380R1 §3, project form (raw-token macro) — the invocation is the tokens name, `!`, opening bracket
// DECISION NEEDED: whitespace between the name, `!` and the opening bracket.
// The paper always writes `name!(`.  Assumed: whitespace is allowed, as
// between any other tokens.  (If `name !(x)` must keep meaning "name followed
// by a negated parenthesized expression" somewhere, this has to be revisited;
// see not-a-macro-call.C.)  PROJECT DESIGN (milestones-r1.md, M4): the
// name is an ordinary consteval function.

#include <meta>

consteval auto identity(std::meta::token_sequence, std::meta::token_sequence arg) -> std::meta::token_sequence { return arg; } consteval identity!(...) = identity;

static_assert(identity!(1) == 1);
static_assert(identity !(2) == 2);
static_assert(identity ! (3) == 3);
static_assert(identity
              !
              (4) == 4);
static_assert(identity ! [5] == 5);
static_assert(identity ! {6} == 6);

// `identity!=(0)` lexes as `identity` `!=` `(0)` and is never an invocation.
constexpr bool neq = identity!=(0);   // compares the function with 0: not an invocation
// clang: Clang warns about the comparison of a function with null.
// expected-warning@-2 {{comparison of function 'identity' not equal to a null pointer is always true}}
static_assert(neq);
