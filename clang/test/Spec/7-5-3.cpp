// recon/spec/behavior.md 7.5, example 3: a decorated friend in a class template: the decorator runs
// for the friend function of each specialization.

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

// `same` (not shown in the example) records the function it received: 1 for a function whose
// parameter is H<int>, 2 for H<char>.
consteval decorator_result same(info target) {
  if (!is_function(target) || identifier_of(target) != "get")
    throw 1;
  info arg = template_arguments_of(type_of(parameters_of(target)[0]))[0];
  log(arg == ^^int ? 1 : arg == ^^char ? 2 : 0);
  return keep();
}

template <class T> struct H { @same friend int get(H) { return 0; } };
static_assert(runs() == 0);
H<int> a;  H<char> b;        // same runs twice: for get(H<int>) and for get(H<char>)
static_assert(runs() == 2 && entry(0) == 1 && entry(1) == 2);
