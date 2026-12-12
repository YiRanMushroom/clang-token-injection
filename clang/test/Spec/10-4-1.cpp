// recon/spec/behavior.md 10.4, example 1: set_body gives a function its body; only the
// function's own decorator may call it, and the function is defined from then on.

// The first run checks the error lines; the second leaves them out (RUN_PROGRAM) and runs the
// program to check the values.
// REQUIRES: cxx-stdlib-run
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -DRUN_PROGRAM %s -o %t
// RUN: %t

#include <meta>
using namespace std::meta;

// Test scaffolding: a record of what ran.
struct Log { };
consteval int runs() { return annotations_of(^^Log).size(); }

consteval decorator_result sb(info f) {
  set_body(f, ^^{ { return 42; } });         // expected-note {{body given by 'set_body' here}}
  return keep();
}

@sb int f1() { return 1; }       // f1() == 42: the written body is never parsed
@sb int f2();                    // f2 is defined now
static_assert(has_definition(^^f2));
#ifndef RUN_PROGRAM
int f2() { return 0; }           // expected-error {{redefinition of 'f2'}}
#endif
struct S { @sb int m(); };       // OK: member functions too
static_assert(has_definition(^^S::m));

#ifndef RUN_PROGRAM
consteval { set_body(^^f1, ^^{ { return 0; } }); }   // expected-error {{could not evaluate consteval block}}
// expected-note@*:* {{'set_body' can change only the declaration being decorated, while its decorators run}}
#endif

// "the written body is never parsed": the body of f1 leaves no trace, so a function whose written
// body has a consteval block that would record its parsing.
@sb int f3() { return (consteval { annotate(^^Log, reflect_constant(1), true); queue_injection(^^{ 1 }); }); }
static_assert(runs() == 0);

int main() { return f1() == 42 && f2() == 42 && S{}.m() == 42 && f3() == 42 ? 0 : 1; }
