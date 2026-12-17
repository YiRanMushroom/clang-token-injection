// recon/spec/behavior.md 4.4: every read-only function of std::meta exists
// in std::meta::native with the same meaning. The functions added with the
// native token sequences: token reflections (1.6), declarations as tokens,
// preprocessor contexts (3.9), is_native_module (4.5), is_open, the
// functions taking enumerations, and reflect_constant(_array, _string).

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -ftoken-reflections --precompile gen.cppm -o gen.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -ftoken-reflections -fPIC -c gen.pcm -o gen.o
// RUN: %clangxx %{cxx-stdlib} -shared gen.o -o libgen%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -ftoken-reflections -fnative-calls=in-process -fnative-module-file=gen.pcm \
// RUN:   -fnative-macro-lib=./libgen%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp

//--- gen.cppm
module;
#include <meta>
#include <string>
#include <vector>
export module gen;

consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}

using namespace std::meta::native;

export namespace gen {
@impl token_sequence default_arg(info p) { return default_argument_of(p); }
@impl token_sequence body(info f) { return body_tokens_of(function_body_of(f)); }
@impl bool has_body(info f) { return is_function_body(function_body_of(f)); }
@impl std::string inits(info ctor) {
  std::string out;
  for (auto &[what, init] : member_initializers_of(function_body_of(ctor)))
    out += display_string_of(what) + "=" + source_text_of(init) + ";";
  return out;
}
@impl int key(info c) { return static_cast<int>(class_key_of(class_definition_of(c))); }
@impl token_sequence members(info c) {
  return member_specification_tokens_of(class_definition_of(c));
}
@impl token_sequence bases(info c) { return base_clause_tokens_of(class_definition_of(c)); }
@impl token_sequence access_here() { return access_specifier(current_access()); }
@impl std::string macro_named(std::string name) {
  for (auto &[n, body] : preprocessor_definitions(macro_definitions_of(current_preprocessor_context())))
    if (n == name)
      return body;
  return "none";
}
@impl token_sequence expanded(token_sequence s) {
  info c = current_preprocessor_context();
  return preprocess(macro_definitions_of(c), translation_unit_of(c), evaluation_place_of(c), s);
}
@impl bool native_unit() { return is_native_module(); }
@impl std::string symbols() {
  return symbol_of(std::meta::operators::op_plus) +
         u8symbol_of(std::meta::operators::op_minus) +
         symbol_of(punctuator::comma);
}
@impl info constant(int v) { return reflect_constant(v); }
@impl info array(std::vector<int> v) { return reflect_constant_array(v); }
@impl info text(std::string s) { return reflect_constant_string(s); }
// 3.3a: a declared type before deduction is a placeholder.
@impl std::string placeholders(info a, info d, info i) {
  std::string out;
  for (info f : {a, d, i})
    out += is_placeholder(return_type_of(f))
               ? (is_decltype_auto(return_type_of(f)) ? "D" : "P")
               : "-";
  return out;
}
} // namespace gen

//--- main.cpp
// expected-no-diagnostics
#include <meta>
#include <string>
#include <vector>

consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}

namespace gen {
@nc consteval std::meta::token_sequence default_arg(std::meta::info);
@nc consteval std::meta::token_sequence body(std::meta::info);
@nc consteval bool has_body(std::meta::info);
@nc consteval std::string inits(std::meta::info);
@nc consteval int key(std::meta::info);
@nc consteval std::meta::token_sequence members(std::meta::info);
@nc consteval std::meta::token_sequence bases(std::meta::info);
@nc consteval std::meta::token_sequence access_here();
@nc consteval std::string macro_named(std::string);
@nc consteval std::meta::token_sequence expanded(std::meta::token_sequence);
@nc consteval bool native_unit();
@nc consteval std::string symbols();
@nc consteval std::meta::info constant(int);
@nc consteval std::meta::info array(std::vector<int>);
@nc consteval std::meta::info text(std::string);
@nc consteval std::string placeholders(std::meta::info, std::meta::info,
                                       std::meta::info);
} // namespace gen

int compute(int x, int y = 10) { int r = x * y; return r + 1; }
static_assert(gen::default_arg(std::meta::parameters_of(^^compute)[1]) == ^^{ 10 });
static_assert(gen::body(^^compute) == ^^{ { int r = x * y; return r + 1; } });
static_assert(gen::has_body(^^compute));

struct Base { constexpr Base(int) {} };
struct W : Base {
  int a;
  W(int x) : Base(x), a(x + 1) {}
};
consteval std::meta::info ctor_of_w() {
  for (auto m : std::meta::members_of(^^W, std::meta::access_context::unchecked()))
    if (std::meta::is_constructor(m) && std::meta::parameters_of(m).size() == 1 &&
        std::meta::type_of(std::meta::parameters_of(m)[0]) == ^^int)
      return m;
  return {};
}
static_assert(gen::inits(ctor_of_w()) == "Base=(x);W::a=(x + 1);");
static_assert(gen::key(^^W) == static_cast<int>(std::meta::class_key::struct_));
static_assert(gen::bases(^^W) == ^^{ Base });

class Acc {
  int hidden;
  consteval { std::meta::queue_injection(gen::access_here() + ^^{ int other; }); }
public:
  consteval { std::meta::queue_injection(gen::access_here() + ^^{ int open; }); }
};
consteval bool is_private_member(std::string_view name) {
  for (auto m : std::meta::members_of(^^Acc, std::meta::access_context::unchecked()))
    if (std::meta::has_identifier(m) && std::meta::identifier_of(m) == name)
      return std::meta::is_private(m);
  return false;
}
static_assert(is_private_member("other") && !is_private_member("open"));

#define TWICE(v) ((v) + (v))
static_assert(gen::macro_named("TWICE(v)") == "( ( v ) + ( v ) )");
static_assert(gen::expanded(^^{ TWICE(2) }) == ^^{ ((2) + (2)) });
static_assert(!gen::native_unit());
static_assert(gen::symbols() == "+-,");
static_assert(gen::constant(42) == std::meta::reflect_constant(42));
static_assert(gen::array(std::vector<int>{1, 2}) == std::meta::reflect_constant_array(std::vector<int>{1, 2}));
static_assert(gen::text("hi") == std::meta::reflect_constant_string("hi"));
auto undeduced();
decltype(auto) undeduced_d();
int plain_int();
static_assert(gen::placeholders(^^undeduced, ^^undeduced_d, ^^plain_int) == "PD-");
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -ftoken-reflections --precompile gen.cppm -o gen.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -ftoken-reflections -fPIC -c gen.pcm -o gen.o
// RUN: %clangxx %{cxx-stdlib} -shared gen.o -o libgen%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -ftoken-reflections -fnative-calls=in-process -fnative-module-file=gen.pcm \
// RUN:   -fnative-macro-lib=./libgen%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
