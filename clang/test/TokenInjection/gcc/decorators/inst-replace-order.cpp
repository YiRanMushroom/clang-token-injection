// Converted from gcc/testsuite/g++.dg/decorators/inst-replace-order.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass %s -o %t
// RUN: %t
// Replace at instantiation: what runs after a replace.  The decorators
// written in the replacement run on the new definition, then the hooks of
// the template that had not run (here: the second on_instantiation of the
// same result); the operations chained to replace apply to the new
// definition; annotations the specialization had survive.  One decorator
// per declaration.

#include <meta>

using namespace std::meta;

consteval decorator_result add_tag(info) {
  return add_members(^^{ static constexpr int tag = 7; });
}
consteval decorator_result add_more(info) {
  return add_members(^^{ static constexpr int more = tag + 1; });
}
consteval void fin(info c) {
  // The final class is the replacement.
  if (!has_identifier(nonstatic_data_members_of(c, access_context::unchecked())[0])
      || identifier_of(nonstatic_data_members_of(c, access_context::unchecked())[0]) != "w")
    throw "not the replacement";
  queue_injection(c, ^^{ static int finalized() { return 1; } });
}
struct mark { int v; };
consteval decorator_result rep(info spec) {
  annotate(spec, reflect_constant(mark{3}));
  return replace(^^{ @add_tag struct Box { int w = 2; }; })
	   .with_next(on_finalize(^^fin));
}
consteval decorator_result hooks(info) {
  return on_instantiation(^^rep).with_next(on_instantiation(^^add_more));
}

@hooks template <class T> struct Box { T v; };

static_assert(Box<int>::tag == 7 && Box<int>::more == 8);
static_assert(annotations_of(^^Box<int>).size() == 1
	      && extract<mark>(annotations_of(^^Box<int>)[0]).v == 3);

int main() {
  if (Box<int>{}.w != 2 || Box<int>::finalized () != 1)
    __builtin_abort ();
}
