// Converted from gcc/testsuite/g++.dg/token-reflections/class-definition.C by dg2lit.py
// XFAIL: *
// clang: needs the token reflection functions (T7-REC).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// project extension X1 — class_definition_of(cls) is a reflection of the class definition; member_specification_tokens_of gives the tokens between its braces

#include <meta>
#include <string_view>
#include <type_traits>

#define FIELD(n) int n = 0

struct Plain {
  int a;
  double b = 0.5 + 1;
  int get() const { return a + later; }   // parsed late; tokens as written
  static constexpr int later = 3;
};
struct Empty {};
class Access {
public:
  FIELD(x);   // a comment
private:
  int y{2};
  friend struct Plain;
  using type = int;
  template <class U> U conv(U u = U()) const;
};
struct Outer {
  struct Inner { int w{4}; Inner() : w(5) { ++w; } };
  struct Later;
  enum E { e1, e2 };
  Inner in;
};
struct Outer::Later { char c; };                    // defined out of line
struct Derived final : Plain, private Empty { int d; };
union U { int i; float f; };
struct Declared;
using Alias = Plain;

consteval std::meta::token_sequence spec(std::meta::info c) {
  return member_specification_tokens_of(class_definition_of(c));
}

// The reflection.
constexpr std::meta::info def = class_definition_of(^^Plain);
static_assert(std::is_same_v<decltype(class_definition_of(^^Plain)), std::meta::info>);
static_assert(is_class_definition(def));
static_assert(!is_class_definition(^^Plain));
static_assert(!is_class_definition(^^int));
static_assert(!is_class_definition(std::meta::info{}));
static_assert(!is_class_definition(function_body_of(^^Plain::get)));
static_assert(!is_function_body(def));
// Equal iff definitions of the same class; never equal to the class.
static_assert(def == class_definition_of(^^Plain));
static_assert(def == class_definition_of(^^Alias));
static_assert(def != class_definition_of(^^Empty));
static_assert(def != ^^Plain);
static_assert(def != std::meta::info{});
template <std::meta::info D> constexpr bool tmpl_arg = is_class_definition(D);
static_assert(tmpl_arg<class_definition_of(^^Plain)>);
// A class definition is not a type, a class, ...
static_assert(!is_type(def) && !is_function(def) && !is_variable(def)
	      && !is_namespace(def) && !is_template(def)
	      && !has_identifier(def) && !has_parent(def) && !is_class_member(def));
consteval bool identifier_throws(std::meta::info r) {
  try { (void)identifier_of(r); return false; }
  catch (const std::meta::exception&) { return true; }
}
static_assert(identifier_throws(def));
static_assert(std::string_view(display_string_of(def)) == "<class-definition of Plain>");

// The tokens: the member-specification, without the braces.
static_assert(std::is_same_v<decltype(member_specification_tokens_of(def)), std::meta::token_sequence>);
static_assert(member_specification_tokens_of(def)
	      == ^^{ int a; double b = 0.5 + 1; int get() const { return a + later; }
		     static constexpr int later = 3; });
static_assert(spec(^^Empty).empty());
static_assert(spec(^^Empty) == ^^{ });
static_assert(spec(^^Access)
	      == ^^{ public: int x = 0; private: int y{2}; friend struct Plain; using type = int;
		     template <class U> U conv(U u = U()) const; });
static_assert(spec(^^Outer)
	      == ^^{ struct Inner { int w{4}; Inner() : w(5) { ++w; } }; struct Later;
		     enum E { e1, e2 }; Inner in; });
static_assert(spec(^^Outer::Inner) == ^^{ int w{4}; Inner() : w(5) { ++w; } });
static_assert(spec(^^Outer::Later) == ^^{ char c; });
static_assert(spec(^^Derived) == ^^{ int d; });     // no class-head, no base-clause
static_assert(spec(^^U) == ^^{ int i; float f; });  // DECIDED: unions too
static_assert(std::string_view(display_string_of(spec(^^Outer::Inner))) == "int w{4}; Inner() : w(5) { ++w; }");

// A local class.
consteval bool local() {
  struct L { int m = 8; int f(int a = 9) { return a + m; } };
  return spec(^^L) == ^^{ int m = 8; int f(int a = 9) { return a + m; } };
}
static_assert(local());

// A class with members that are token sequences and reflections.
struct Meta {
  static constexpr auto t = ^^{ int v; };
  static constexpr auto r = ^^Plain::a;
};
static_assert(spec(^^Meta).size() == 22);

// The whole class goes back together.
static_assert(^^{ struct Copy { \(member_specification_tokens_of(class_definition_of(^^Outer::Later))) }; }
	      == ^^{ struct Copy { char c; }; });

consteval { __report_tokens (spec (^^Outer::Later)); }  // expected-note {{token sequence: char c;}}
