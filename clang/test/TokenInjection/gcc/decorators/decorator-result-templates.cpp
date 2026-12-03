// Converted from gcc/testsuite/g++.dg/decorators/decorator-result-templates.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Structured decorator results on templates (user decision; open-entity
// design: the redefine case is in decorator-result-templates-needs-remove.C): before the
// template-head (target: the template) and per specialization (after the
// head, or attached with on_instantiation); define_outside into the
// enclosing or a given namespace.

#include <meta>
#include <functional>

using namespace std::meta;

namespace detail {
  template <class T> std::size_t adl_hash(const T& x) { return hash(x); }
}

// The motivating case: a std::hash specialization for every Box<T>, and a
// hash friend added to each specialization while it is open
// (on_instantiation runs before the specialization is completed).
consteval decorator_result add_hash_friend(info cls) {
  return add_members(^^{
    friend std::size_t hash(const \(cls)& x) { return std::hash<decltype(x.v)>{}(x.v) + 1; }
  });
}
consteval decorator_result hashable(info tmpl) {
  return define_outside(^^{
    template <class T> struct std::hash<\(id(identifier_of(tmpl)))<T>> {
      std::size_t operator()(const \(id(identifier_of(tmpl)))<T>& x) const { return detail::adl_hash(x); }
    };
  }).with_next(on_instantiation(^^add_hash_friend));
}
@hashable template <class T> struct Box { T v; };

// The orders of t16: hash used after Box<int> is complete, hash<Box<long>>
// named before Box<long> is instantiated, inside a function template.
std::size_t a() { Box<int> b{1}; return std::hash<Box<int>>{}(b); }
std::size_t b() { return std::hash<Box<long>>{}(Box<long>{1}); }
template <class T> std::size_t c(T x) { Box<T> bx{x}; return std::hash<Box<T>>{}(bx); }
std::size_t cc = c<short>(2);

// add_members to the class template's pattern (names the parameter).
consteval decorator_result with_size(info) {
  return add_members(^^{ static constexpr std::size_t value_size = sizeof(T); });
}
@with_size template <class T> struct S { T v; };
static_assert(S<long>::value_size == sizeof(long));

// After the template-head: add_members to that specialization only (it is
// open: sizeof of it would be ill-formed, its template argument is used).
consteval decorator_result per_spec(info cls) {
  return add_members(^^{ static constexpr int tag = sizeof(\(template_arguments_of(cls)[0])); });
}
template <class T> @per_spec struct P { T v; };
static_assert(P<char>::tag == 1 && P<double>::tag == sizeof(double));

// define_outside into a given namespace and into the enclosing one.
namespace target { }
consteval decorator_result out_ns(info p) {
  return define_outside(^^{ constexpr int from_out_ns = 1; }, ^^target)
	   .with_next(define_outside(^^{ constexpr int from_enclosing = 2; }));
}
namespace inner {
  struct M {
    @out_ns int member;
  };
}
static_assert(target::from_out_ns == 1 && inner::from_enclosing == 2);

int main() {
  if (a() != std::hash<int>{}(1) + 1 || b() != std::hash<long>{}(1) + 1
      || cc != std::hash<short>{}(2) + 1)
    __builtin_abort ();
}
