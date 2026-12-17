// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdeclspec -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Review items: decorated enumerators (U3), member macro access (R2),
// std::meta::preprocess and import_macro (P1, P2), printed token literals
// and thrown strings (M7), escaping std::meta::exception (M9).

#include <meta>
#include <gtl/preprocessor>
#include <string_view>
using namespace std::meta;
using seq = token_sequence;

// U3: enumerators may be decorated; annotate, replace (the tokens are
// enumerators), discard (hidden, keeps its value); the decorator runs when the
// enumerator is declared.
struct Label { int v; };
consteval decorator_result label(info e) {
  annotate(e, reflect_constant(Label{7}));
  return keep();
}
// The tokens begin with the enumerator itself; further enumerators follow.
consteval decorator_result two(info e) {
  return replace(^^{ \(id(identifier_of(e))), magenta });
}
consteval decorator_result gone(info) { return discard(); }
enum class Color { red, @label green, @two teal, @gone grey, blue };
static_assert(annotations_of(^^Color::green).size() == 1);
static_assert((int)Color::teal == 2 && (int)Color::magenta == 3 && (int)Color::blue == 5);
enum Plain { p0, @two p1, @gone p2, p3 };
static_assert(p1 == 1 && magenta == 2 && p3 == 4);
template <class T> struct Holder {
  enum class E { a, @label b, @two c, @gone d, e };
};
static_assert(annotations_of(^^Holder<int>::E::b).size() == 1);
static_assert((int)Holder<int>::E::c == 2 && (int)Holder<int>::E::magenta == 3 &&
              (int)Holder<int>::E::e == 5);
consteval decorator_result seen(info e) {
  if (!is_enumerator(e) || identifier_of(e) != "late")
    throw "not the enumerator";
  return keep();
}
enum Seen { early, @seen late };

// R2: a member macro is named like a static member function.
consteval seq one(seq, seq) { return ^^{ 1 }; }
class P {
  consteval hidden!(...) = one;     // expected-note 2 {{implicitly declared private here}}
public:
  consteval shown!(...) = one;
  static constexpr int in = hidden!();
  friend int fr();
};
int r2a = P::shown!();
int r2b = P::hidden!();             // expected-error {{'hidden!' is a private member of 'P'}}
int fr() { return P::hidden!(); }
struct Q : P { int g() { return P::hidden!(); } };   // expected-error {{'hidden!' is a private member of 'P'}}

// P1: preprocess applies # and ## to the arguments as written.
#define OBJ (1 + 2)
#define STR(x) #x
#define CAT(a, b) a##b
#define SQ(x) ((x) * (x))
constexpr auto here = current_preprocessor_context();
constexpr auto defs = macro_definitions_of(here);
static_assert(preprocess(defs, translation_unit_of(here), evaluation_place_of(here),
                         tokenize("STR(OBJ)")) == ^^{ "OBJ" });
static_assert(preprocess(defs, translation_unit_of(here), evaluation_place_of(here),
                         tokenize("CAT(OBJ, 1)")) == ^^{ OBJ1 });

// P2: import_macro takes a macro name, not a parameter list.
consteval { queue_injection(gtl::import_macro(defs, "SQ", "sq")); }
static_assert(sq!(3) == 9);
consteval { queue_injection(gtl::import_macro(defs, "SQ(x)", "y")); }   // expected-error {{cannot import macro 'SQ(x)': the macro definitions have no such macro}}

// M7a: a failed static_assert prints a token literal as written.
static_assert(^^{ 3.5 } == ^^{ 4 });            // expected-error {{static assertion failed due to requirement '^^{ 3.5 } == ^^{ 4 }'}}
constexpr int k = 2;
static_assert(^^{ a \(reflect_constant(k)) } == ^^{ 4 });   // expected-error {{requirement '^^{ a \(reflect_constant(k)) } == ^^{ 4 }'}}

// M7b: display_string_of keeps the spelling of a literal.
static_assert(display_string_of(^^{ 3.5 }) == "3.5");

// M7c: an uncaught string is printed as its text.
consteval { throw "plain text"; }              // expected-error {{could not evaluate consteval block}} expected-note {{uncaught exception of type 'const char *': 'plain text'}}

// M9: an escaping std::meta::exception is the error, at its where() (by
// default where it was constructed), with a note at the entity it carries
// (spec 2.1).
struct Carried {};
consteval { throw std::meta::exception(u8"carried here", ^^Carried); }   // expected-error {{carried here}}
consteval { throw std::meta::exception(u8"no entity", info{}); }   // expected-error {{no entity}}
consteval decorator_result fails(info) { throw std::meta::exception(u8"decorator failed", info{}); }   // expected-error {{decorator failed}}
@fails int decorated;

// M4: GNU and Microsoft attributes mix with decorators in any order.
consteval decorator_result same(info) { return keep(); }
@same __declspec(noinline) int m4a() { return 1; }
@same __attribute__((noinline)) int m4b() { return 2; }
__declspec(noinline) @same int m4c() { return 3; }
__attribute__((noinline)) @same [[nodiscard]] int m4d() { return 4; }
@same __declspec(noinline) @same int m4e() { return 5; }

// M5: source_text_of on macro arguments also in a template.
consteval seq spell_impl(seq, seq args) {
  return ^^{ \(std::meta::str_lit(std::meta::source_text_of(args))) };
}
consteval spell!(...) = spell_impl;
template <class T> constexpr const char *spelled() { return spell!(3.5 +  1); }
static_assert(std::string_view(spelled<int>()) == "3.5 +  1");
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdeclspec -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
