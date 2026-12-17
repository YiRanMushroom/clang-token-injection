// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

// Spec 5.4a (P3294 e09d95e): annotations_of on a using-declaration or a macro
// reflection, which members_of lists, is an empty list.
#include <meta>
using namespace std::meta;
using seq = token_sequence;
namespace n {
namespace inner { int v; }
using inner::v;
consteval seq impl(seq, seq) { return ^^{ 1 }; }
consteval mac!(...) = impl;
[[=1]] int annotated;
}
consteval int count_annotations(info ns) {
  int n = 0;
  for (info m : members_of(ns, access_context::unprivileged()))
    n += annotations_of(m).size();
  return n;
}
static_assert(count_annotations(^^n) == 1);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
