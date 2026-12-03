// Converted from gcc/testsuite/g++.dg/decorators/nested-copy.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections %s -o %t
// RUN: %t
// X2 decorators — a decorated class nested in a decorated class: the decorators run on the real classes while they are open, at their closing braces, and the X1 reflections of their definitions work there (combination test t06, ported from class(metafn)).  The part that copied the body into a replacement class is in nested-copy-needs-remove.C.

#include <meta>

using std::meta::info;
using result = std::meta::decorator_result;

consteval result nothing(info) { return std::meta::keep(); }

struct Base { };
consteval result inspect_class(info cls) {
  auto def = class_definition_of(cls);
  if (class_key_of(def) != std::meta::class_key::struct_) throw "class key";
  if (base_clause_tokens_of(def).size() != 2) throw "base clause";        // public Base
  if (member_specification_tokens_of(def).size() == 0) throw "body";
  return std::meta::add_members(^^{ static constexpr bool inspected = true; });
}

@nothing @nothing struct Outer2 {
  @inspect_class struct Deep : public Base { constexpr int f(int x = 4) { return x - 1; } };
  Deep d;
};
static_assert(Outer2{}.d.f() == 3 && Outer2::Deep::inspected);

// Function bodies and default arguments of a class at namespace scope:
// its decorators run before the member function bodies are parsed (they
// are parsed at the end of the class), so the bodies are inspected by an
// on_finalize metafunction, which runs on the complete class.
consteval void inspect_bodies(info cls) {
  for (auto m : members_of(cls, std::meta::access_context::unchecked()))
    if (is_function(m) and has_identifier(m) and identifier_of(m) == "f") {
      if (body_tokens_of(function_body_of(m)).size() != 7) throw "function body";  // { return x - 1; }
      if (default_argument_of(parameters_of(m)[0]).size() != 1) throw "default argument";
    }
}
consteval result inspect_functions(info cls) {
  return inspect_class(cls).with_next(std::meta::on_finalize(^^inspect_bodies));
}
@inspect_functions @nothing struct Top : public Base { constexpr int f(int x = 4) { return x - 1; } };
static_assert(Top{}.f() == 3 && Top::inspected);

// A queued injection is parsed from tokens too.
consteval {
  std::meta::queue_injection(^^{ struct Injected { int g() { return 1; } }; });
}
static_assert(member_specification_tokens_of(class_definition_of(^^Injected)).size() == 9);

int main() {
  Outer2 o;
  if (o.d.f() != 3) __builtin_abort();
}
