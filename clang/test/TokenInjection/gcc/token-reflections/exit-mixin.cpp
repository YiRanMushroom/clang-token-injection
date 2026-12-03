// Converted from gcc/testsuite/g++.dg/token-reflections/exit-mixin.C by dg2lit.py
// XFAIL: *
// clang: needs the token reflection functions (T7-REC).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// project extension X1 — exit example, without injection: a "mixin" that puts the members of two classes into the text of a third

#include <meta>
#include <string_view>

struct Counter {
  int count = 0;
  void bump() { ++count; }
};
struct Named {
  const char* name = "none";
  const char* who() const { return name; }
};

consteval std::meta::token_sequence combine(std::string_view name, std::meta::info a, std::meta::info b) {
  return ^^{
    struct \(std::meta::id(name)) {
      \(member_specification_tokens_of(class_definition_of(a)))
      \(member_specification_tokens_of(class_definition_of(b)))
    };
  };
}

static_assert(combine("Combined", ^^Counter, ^^Named)
	      == ^^{ struct Combined {
		       int count = 0;
		       void bump() { ++count; }
		       const char* name = "none";
		       const char* who() const { return name; }
		     }; });

consteval { std::constexpr_print_str(display_string_of(combine("Combined", ^^Counter, ^^Named))); }
// expected-note-re@-1 {{constexpr message: struct Combined {{.}} int count = 0; void bump{{..}} {{.}} {{..}}count; {{.}} const char{{ ?}}*{{ ?}}name = "none"; const char{{ ?}}*{{ ?}}who{{..}} const {{.}} return name; {{.}} {{.}};}}
