// recon/spec/behavior.md 13 (before 13.1), example 1: the three things that may follow `@`, told apart by what the name is.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval decorator_result after(info target);     // a metafunction on the parsed declaration
consteval decorator_result before(seq decl);       // a metafunction on the tokens, before parsing
@std::meta::macro consteval seq m(seq, seq args);  // a macro

// The definitions the example leaves out; each tells what it was given.
consteval decorator_result after(info target) {
  if (!is_function(target) || identifier_of(target) != "fa")
    throw 1;
  annotate(target, reflect_constant(1));
  return keep();
}
consteval decorator_result before(seq decl) {
  if (decl != ^^{ int fb(); })
    throw 2;
  return replace(^^{ long fb(); });
}
consteval seq m(seq receiver, seq args) {
  if (!receiver.empty())
    throw 3;
  return ^^{ [[= \(args)]] };
}

@after int fa();             // after(^^fa), once fa has been declared
@before int fb();            // before(`int fb();`), before it is parsed
@m{7} int fm();              // the macro call m!{7}

static_assert(annotations_of(^^fa).size() == 1 && extract<int>(annotations_of(^^fa)[0]) == 1);
static_assert(return_type_of(^^fb) == ^^long);
static_assert(annotations_of(^^fm).size() == 1 && extract<int>(annotations_of(^^fm)[0]) == 7);
