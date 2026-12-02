// Converted from gcc/testsuite/g++.dg/decorators/nested-copy-remove.C by dg2lit.py
// REQUIRES: token-injection-run
// RUN: %clangxx -std=c++26 -freflection -ftoken-injection -fmetaclass -ftoken-reflections %s -o %t
// RUN: %t
// A decorated class nested in a decorated class whose decorator copies the
// body (ported from the prototype model): copy removes every member of the
// open class and adds the member-specification again from its tokens (X1),
// so the nested decorated class is parsed again from the copied tokens and
// its decorator runs again, on a class whose X1 reflections work.

#include <meta>

using namespace std::meta;
using seq = token_sequence;

consteval void remove_all(info cls) {
  for (info m : members_of(cls, access_context::unchecked()))
    if (!is_special_member_function(m) || is_user_declared(m))
      remove(m);
}

// Copies the body (X1) and adds a marker.
consteval decorator_result copy(info cls) {
  seq body = member_specification_tokens_of(class_definition_of(cls));
  remove_all(cls);
  return add_members(^^{ public: \(body) static constexpr bool copied = true; });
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
