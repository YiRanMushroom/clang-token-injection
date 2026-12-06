// Converted from gcc/testsuite/g++.dg/decorators/on-definition.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections %s -o %t
// RUN: %t
// on_definition: the metafunction runs on the final entity when it gets its definition: a member function defined in its class after the class is complete (its body parsed: function_body_of works), a function declared first at its later definition (out of class, at namespace scope), a class declared first when it is completed; if it is defined when the decorators finish, it runs like on_finalize

#include <meta>

using namespace std::meta;

int calls;

// A traced copy of the function next to it: its body, in a lambda, plus 100.
consteval decorator_result make_traced(info f) {
  token_sequence body = body_tokens_of(function_body_of(f));
  return define_outside(^^{
    inline int \(id("traced_", identifier_of(f)))(int x) {
      ++calls;
      auto inner = [&]() -> int \(body);
      return inner() + 100;
    }
  });
}
consteval decorator_result traced(info) { return on_definition(^^make_traced); }

struct C {
  @traced static int twice(int x) { return 2 * x; }   // defined in the class
  @traced static int thrice(int x);                   // defined below
};

int C::thrice(int x) { return 3 * x; }

@traced int four(int x);
int four(int x) { return 4 * x; }

// A class declared first.
consteval decorator_result count_fields(info c) {
  return define_outside(^^{
    constexpr int \(id("fields_of_", identifier_of(c)))
      = \(std::meta::reflect_constant(nonstatic_data_members_of(c, access_context::unchecked()).size()));
  });
}
consteval decorator_result on_def_fields(info) { return on_definition(^^count_fields); }

@on_def_fields struct F;
struct F { int a, b, c; };
static_assert(fields_of_F == 3);

int main() {
  if (traced_twice(1) != 102 || traced_thrice(2) != 106 || traced_four(3) != 112
      || calls != 3)
    __builtin_abort();
}
