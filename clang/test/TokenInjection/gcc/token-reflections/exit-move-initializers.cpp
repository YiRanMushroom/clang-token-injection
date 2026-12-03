// Converted from gcc/testsuite/g++.dg/token-reflections/exit-move-initializers.C by dg2lit.py
// XFAIL: *
// clang: needs the token reflection functions (T7-REC).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// project extension X1 — exit example, without injection: carry a class's default member initializers and a constructor's mem-initializer-list and body over into the text of another class

#include <meta>
#include <string_view>

struct Src {
  int a = 1 + 2;
  double b{0.5};
  int c;
  Src(int x) : a(x), c{x * 2} { c += a; }
};

consteval std::meta::info ctor(std::meta::info cls) {
  for (auto m : members_of(cls, std::meta::access_context::unchecked()))
    if (is_constructor(m) && is_user_provided(m)) return m;
  throw "no constructor";
}

consteval std::meta::token_sequence clone(std::meta::info cls, std::string_view name) {
  std::meta::token_sequence body;
  for (auto m : nonstatic_data_members_of(cls, std::meta::access_context::unchecked())) {
    body += ^^{ \(type_of(m)) \(std::meta::id(identifier_of(m))) };
    if (has_default_member_initializer(m)) {
      auto init = default_initializer_of(m);
      if (token_kind_of(init.front()) == std::meta::token_kind::punctuator
	  && punctuator_of(init.front()) == std::meta::punctuator::left_brace)
	body += init;
      else
	body += ^^{ = \(init) };
    }
    body += ^^{ ; };
  }
  auto fb = function_body_of(ctor(cls));
  std::meta::list_builder inits(^^{ , });
  for (auto [what, init] : member_initializers_of(fb))
    inits += ^^{ \(std::meta::id(identifier_of(what))) \(init) };
  body += ^^{ \(std::meta::id(name))(int x) : \(inits) \(body_tokens_of(fb)) };
  return ^^{ struct \(std::meta::id(name)) { \(body) }; };
}

consteval { std::constexpr_print_str(display_string_of(clone(^^Src, "Dst"))); }
// expected-note-re@-1 {{constexpr message: struct Dst {{.}} {{..}}int a = 1 {{.}} 2{{ ?}}; {{..}}double b{{.[.e0-9-]*. ?}}; {{..}}int c{{ ?}}; Dst{{.}}int x{{.}} : a {{.}}x{{.}} , c {{.}}x {{.}} 2{{.}} {{.}} c {{.}}= a; {{.}} {{.}};}}
