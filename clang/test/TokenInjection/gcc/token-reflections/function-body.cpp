// Converted from gcc/testsuite/g++.dg/token-reflections/function-body.C by dg2lit.py
// XFAIL: *
// clang: needs the token reflection functions (T7-REC).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// project extension X1 — function_body_of(f) is a reflection of the function body; body_tokens_of gives its compound-statement with the braces

#include <meta>
#include <string_view>
#include <type_traits>
#include <vector>

#define TWICE(x) ((x) * 2)

int add_one(int x) { return x + 1; }
void empty() {}
int with_macro(int x) { return TWICE(x); /* comment */ }
constexpr int nested(int x) { if (x) { return 1; } return 0; }
consteval int immediate() { return 7; }
auto trailing(int x) noexcept -> int { return x; }
int declared_first(int);
int declared_first(int y) { return y; }
// Tokens the parser rewrites in place: template-ids, nested-name-specifiers, decltype.
int rewritten(int z) { std::vector<int> v; decltype(z) w = std::vector<int>::size_type(); return w + v.size(); }

// The reflection.
static_assert(std::is_same_v<decltype(function_body_of(^^add_one)), std::meta::info>);
static_assert(is_function_body(function_body_of(^^add_one)));
static_assert(!is_function_body(^^add_one));
static_assert(!is_function_body(^^int));
static_assert(!is_function_body(std::meta::info{}));
// Equal iff bodies of the same function; never equal to the function.
static_assert(function_body_of(^^add_one) == function_body_of(^^add_one));
static_assert(function_body_of(^^add_one) != function_body_of(^^empty));
static_assert(function_body_of(^^add_one) != ^^add_one);
static_assert(function_body_of(^^add_one) != std::meta::info{});
constexpr std::meta::info held = function_body_of(^^add_one);
static_assert(held == function_body_of(^^add_one));
template <std::meta::info B> constexpr bool tmpl_arg = is_function_body(B);
static_assert(tmpl_arg<function_body_of(^^add_one)>);
// A body is not a function, a type, a value, ...
static_assert(!is_function(held) && !is_type(held) && !is_variable(held) && !is_value(held)
	      && !is_namespace(held) && !is_template(held) && !is_class_member(held)
	      && !is_namespace_member(held) && !has_identifier(held)
	      && !is_public(held) && !is_static_member(held) && !has_parent(held)
	      && !is_function_parameter(held) && !is_special_member_function(held));
static_assert(std::string_view(display_string_of(held)) == "<function-body of int add_one(int)>");

// The tokens: the compound-statement, braces included.
consteval std::meta::token_sequence body(std::meta::info f) { return body_tokens_of(function_body_of(f)); }

static_assert(std::is_same_v<decltype(body_tokens_of(held)), std::meta::token_sequence>);
static_assert(body_tokens_of(held) == ^^{ { return x + 1; } });
static_assert(body(^^add_one) != ^^{ return x + 1; });   // braces included
static_assert(body(^^empty) == ^^{ {} });
static_assert(body(^^empty).size() == 2);
static_assert(body(^^with_macro) == ^^{ { return ((x) * 2); } });
static_assert(body(^^nested) == ^^{ { if (x) { return 1; } return 0; } });
static_assert(body(^^immediate) == ^^{ { return 7; } });
static_assert(body(^^trailing) == ^^{ { return x; } });
static_assert(body(^^declared_first) == ^^{ { return y; } });
static_assert(body(^^rewritten)
	      == ^^{ { std::vector<int> v; decltype(z) w = std::vector<int>::size_type(); return w + v.size(); } });
static_assert(std::string_view(display_string_of(body(^^add_one))) == "{ return x + 1; }");

struct S {
  int v;
  int get() const { return v + later; }            // body parsed late; tokens still recorded
  static int stat() { return 1; }
  int out_of_class(int);
  S(int a) : v(a) { v += 1; }           // the compound-statement only
  ~S() { v = 0; }
  operator int() const { return v; }
  S& operator+=(int d) { v += d; return *this; }
  static constexpr int later = 1;
};
int S::out_of_class(int k) { return v * k; }

enum class Kind { ctor, dtor, conversion };
consteval std::meta::info find(std::meta::info cls, Kind k) {
  for (auto m : members_of(cls, std::meta::access_context::unchecked())) {
    if (k == Kind::ctor && is_constructor(m) && is_user_provided(m)) return m;
    if (k == Kind::dtor && is_destructor(m)) return m;
    if (k == Kind::conversion && is_conversion_function(m)) return m;
  }
  throw "not found";
}

static_assert(body(^^S::get) == ^^{ { return v + later; } });
static_assert(body(^^S::stat) == ^^{ { return 1; } });
static_assert(body(^^S::out_of_class) == ^^{ { return v * k; } });
static_assert(body(^^S::operator+=) == ^^{ { v += d; return *this; } });
static_assert(body(find(^^S, Kind::ctor)) == ^^{ { v += 1; } });
static_assert(body(find(^^S, Kind::dtor)) == ^^{ { v = 0; } });
static_assert(body(find(^^S, Kind::conversion)) == ^^{ { return v; } });

// The body goes straight after a declarator.
static_assert(^^{ int g(int x) \(body_tokens_of(function_body_of(^^add_one))) }
	      == ^^{ int g(int x) { return x + 1; } });

consteval { __report_tokens (body (^^S::operator+=)); }  // expected-note-re {{token sequence: {{.}} v += d; return *this; {{.}}}}
