// recon/spec/behavior.md 9.3, example 1: on_finalize runs its function when nothing more will
// change about the entity (class complete, initializer parsed, bodies of the class parsed).

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;

// Test scaffolding: a record of what ran, in order.
struct Log { };
consteval void log(int code) { annotate(^^Log, reflect_constant(code), true); }
consteval int runs() { return annotations_of(^^Log).size(); }
consteval int entry(int i) { return extract<int>(annotations_of(^^Log)[i]); }

// In place of the example's comment, fin records what it was given: for a class 1000 + size_of(c)
// (so size_of works), for a variable 2000, for a function 3000, plus 1 when its class is complete.
consteval void fin(info c) { /* c is settled: for a class, size_of(c) works */
  if (is_type(c))
    log(1000 + size_of(c));
  else if (is_variable(c))
    log(2000);
  else if (is_function(c))
    log(3000 + is_complete_type(parent_of(c)));
  else
    log(-1);
}
consteval decorator_result d(info) { return on_finalize(^^fin); }

@d struct A { };                 // fin runs right after A is complete
static_assert(runs() == 1 && entry(0) == 1000 + sizeof(A));

@d struct B;                     // nothing yet: B has no definition
static_assert(runs() == 1);
struct B { };                    // fin runs here
static_assert(runs() == 2 && entry(1) == 1000 + sizeof(B));

@d int v = 1;                    // fin runs after the initializer
static_assert(runs() == 3 && entry(2) == 2000);

struct M {
  @d int f() { return 1; }       // fin runs after M is complete and its function bodies are parsed
  static_assert(runs() == 3);    // not yet
};
static_assert(runs() == 4 && entry(3) == 3001);

// "after the initializer", "after its function bodies are parsed": the initializer and the body of
// the example leave no trace, so the same declarations again with a consteval block in them that
// records when it is parsed (7 and 8): it comes before the entry of fin.
@d int v2 = (consteval { log(7); queue_injection(^^{ 1 }); });
static_assert(runs() == 6 && entry(4) == 7 && entry(5) == 2000);

struct M3 {
  @d int f() { return (consteval { log(8); queue_injection(^^{ 1 }); }); }
};
static_assert(runs() == 8 && entry(6) == 8 && entry(7) == 3001);
