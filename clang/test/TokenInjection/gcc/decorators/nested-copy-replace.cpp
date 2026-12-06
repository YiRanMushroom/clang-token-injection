// Converted from gcc/testsuite/g++.dg/decorators/nested-copy-replace.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -Xclang -ftoken-reflections %s -o %t
// RUN: %t
// A decorated class nested in a decorated class whose decorator copies the
// body: copy replaces the class (std::meta::replace) by one whose
// member-specification is the old one's tokens (X1), so the nested
// decorated class is parsed again from the copied tokens and its decorator
// runs again, on a class whose X1 reflections work.

#include <meta>

using namespace std::meta;
using seq = token_sequence;

// Copies the body (X1) and adds a marker.
consteval decorator_result copy(info cls) {
  seq body = member_specification_tokens_of(class_definition_of(cls));
  // The marker once (a class copied twice already has it).
  bool marked = false;
  for (info m : members_of(cls, access_context::unchecked()))
    if (has_identifier(m) && identifier_of(m) == "copied")
      marked = true;
  if (!marked)
    body += ^^{ static constexpr bool copied = true; };
  return replace(^^{ struct \(id(identifier_of(cls))) { public: \(body) }; });
}

@copy struct Outer {
  @copy struct Inner { int a = 1; };
  Inner in;
  int b = 2;
};
static_assert(Outer::copied && Outer::Inner::copied && Outer{}.in.a == 1);

// Two outer copies: the inner decorator runs on the written class and on
// each copy, and its X1 queries work every time.
struct Base { };
consteval decorator_result inspect_class(info cls) {
  auto def = class_definition_of(cls);
  if (class_key_of(def) != class_key::struct_) throw "class key";
  if (base_clause_tokens_of(def).size() != 2) throw "base clause";        // public Base
  if (member_specification_tokens_of(def).size() == 0) throw "body";
  return keep();
}

@copy @copy struct Outer2 {
  @inspect_class struct Deep : public Base { constexpr int f(int x = 4) { return x - 1; } };
  Deep d;
};
static_assert(Outer2{}.d.f() == 3);

// Function bodies and default arguments of a class whose members come
// from copied tokens: parsed after completion, so checked in on_finalize.
consteval void inspect_functions_fin(info cls) {
  for (auto m : members_of(cls, access_context::unchecked()))
    if (is_function(m) and has_identifier(m) and identifier_of(m) == "f") {
      if (body_tokens_of(function_body_of(m)).size() != 7) throw "function body";  // { return x - 1; }
      if (default_argument_of(parameters_of(m)[0]).size() != 1) throw "default argument";
    }
}
consteval decorator_result inspect_functions(info) {
  return on_finalize(^^inspect_functions_fin);
}
@inspect_functions @copy struct Top : public Base { constexpr int f(int x = 4) { return x - 1; } };
static_assert(Top{}.f() == 3 && Top::copied);

// A queued injection is parsed from tokens too.
consteval {
  queue_injection(^^{ struct Injected { int g() { return 1; } }; });
}
static_assert(member_specification_tokens_of(class_definition_of(^^Injected)).size() == 9);

int main() {
  Outer o;
  if (o.in.a + o.b != 3) __builtin_abort();
}
