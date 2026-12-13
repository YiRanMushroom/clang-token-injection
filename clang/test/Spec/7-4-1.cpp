// recon/spec/behavior.md 7.4, example 1: a decorator after the template-head runs for each
// specialization, one before the template-head runs once, on the template.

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

// `same` (not shown in the example) records what it received: 100 for a function template; for a
// specialization of a function template 1 (T = int) or 2 (T = char).
consteval decorator_result same(info target) {
  if (is_function_template(target))
    log(100);
  else if (is_function(target) && has_template_arguments(target))
    log(template_arguments_of(target)[0] == ^^int ? 1 : template_arguments_of(target)[0] == ^^char ? 2 : 0);
  else
    log(-1);
  return keep();
}

template <class T> @same T tf(T);    // after the template-head: runs for each specialization (chapter 12)
static_assert(runs() == 0);
@same template <class T> T tg(T);    // before the template-head: runs once, on the template itself
static_assert(runs() == 1 && entry(0) == 100);

void use() { tf(1); tf('c'); tf(2); tg(1); tg('c'); }
static_assert(runs() == 3 && entry(1) == 1 && entry(2) == 2);
