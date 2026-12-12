// recon/spec/behavior.md 13.3, example 1: `@m{args}` is the macro call `m!{args}`; what it returns stands in front of the declaration.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;
using seq = token_sequence;

// 7.2: an object that is a decorator; this one annotates with k.
struct Maker {
  int k;
  consteval decorator_result operator()(info target) const {
    annotate(target, reflect_constant(k));
    return keep();
  }
};
consteval Maker make(int k) { return Maker{k}; }

@std::meta::macro
consteval seq value_is(seq, seq args) { return ^^{ @(make(\(args))) }; }

@value_is{3} int a();        // reads as:  @(make(3)) int a();
@value_is!{3} int b();       // the same

@(make(3)) int written();

consteval bool same_annotations(info x, info y) {
  auto ax = annotations_of(x), ay = annotations_of(y);
  if (ax.size() != ay.size())
    return false;
  for (std::size_t i = 0; i < ax.size(); ++i)
    if (type_of(ax[i]) != type_of(ay[i]) || extract<int>(ax[i]) != extract<int>(ay[i]))
      return false;
  return true;
}
static_assert(annotations_of(^^written).size() == 1 && extract<int>(annotations_of(^^written)[0]) == 3);
static_assert(same_annotations(^^a, ^^written));
static_assert(same_annotations(^^b, ^^written));
static_assert(type_of(^^a) == type_of(^^written) && type_of(^^b) == type_of(^^written));
