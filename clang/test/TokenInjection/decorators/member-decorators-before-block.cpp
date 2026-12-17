// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -Xclang -fdecorators -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

// A member's decorators run as the member is parsed (spec 8.3), also in a
// specialization of a class template: a consteval block after the member sees
// what they did, as in a class that is not a template.

#include <meta>
using namespace std::meta;

struct tag { int k; };
consteval decorator_result mark(info m) {
  annotate(m, reflect_constant(tag{1}));
  return keep();
}
consteval token_sequence count_marked(info c) {
  int n = 0;
  for (info m : nonstatic_data_members_of(c, access_context::unchecked()))
    if (!annotations_of_with_type(m, ^^tag).empty())
      ++n;
  return ^^{ static constexpr int marked = \(reflect_constant(n)); };
}

struct Plain { @mark int v; int w; consteval { queue_injection(count_marked(^^Plain)); } };
static_assert(Plain::marked == 1);

template <class T>
struct Tmpl { @mark T v; @mark T u; int w; consteval { queue_injection(count_marked(^^Tmpl)); } };
static_assert(Tmpl<int>::marked == 2);

// The block given by a decorator of the class template, as template code:
// a plain block, which runs for each specialization (a bracketed block
// would run once, where the template is defined: spec 2.6).
consteval decorator_result counted(info c) {
  return add_members(^^{ consteval { queue_injection(count_marked(^^\(id(identifier_of(c))))); } });
}
@counted template <class T> struct Added { @mark T v; int w; };
static_assert(Added<char>::marked == 1);

// A block between two members sees the first one marked only.
template <class T>
struct Between {
  @mark T v;
  consteval { queue_injection(count_marked(^^Between)); }
  @mark T u;
};
static_assert(Between<long>::marked == 1);
