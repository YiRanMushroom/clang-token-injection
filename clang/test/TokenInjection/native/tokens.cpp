// recon/spec/behavior.md 4.4: std::meta::native::token_sequence and token,
// the native counterparts of chapter 1. They cross as handles valid during
// the call (wire<token_sequence> both ways), keep their locations, and have
// the read-only operations of std::meta's token types.

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile gen.cppm -o gen.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c gen.pcm -o gen.o
// RUN: %clangxx %{cxx-stdlib} -shared gen.o -o libgen%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-calls=in-process -fnative-module-file=gen.pcm \
// RUN:   -fnative-macro-lib=./libgen%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-calls=isolated -fnative-module-file=gen.pcm \
// RUN:   -fnative-macro-lib=./libgen%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-calls=in-process -fnative-module-file=gen.pcm \
// RUN:   -fnative-macro-lib=./libgen%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -DORIGIN main.cpp 2>&1 | FileCheck %s --check-prefix=ORIGIN
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-calls=isolated -fnative-module-file=gen.pcm \
// RUN:   -fnative-macro-lib=./libgen%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -DORIGIN main.cpp 2>&1 | FileCheck %s --check-prefix=ORIGIN

// native::tokenize with a text_origin (spec 1.3): the error is at the origin,
// with one note at the call that made the tokens.
// ORIGIN:      rows.def:5:3: error: use of undeclared identifier 'boom'
// ORIGIN-NOT:  {{error|note}}
// ORIGIN:      main.cpp:[[#]]:40: note: in tokens made by tokenize here
// ORIGIN-NEXT: queue_injection(gen::originated(^^origin_x));

//--- gen.cppm
module;
#include <gtl/tokens>
#include <meta>
#include <string>
#include <vector>
export module gen;

consteval std::meta::decorator_result impl(std::meta::info f) {
  return std::meta::native_consteval_implementation_as(f, "");
}

using namespace std::meta::native;

export namespace gen {
// The example of 4.4: tokens in, tokens out, injected by the caller.
@impl token_sequence getters(token_sequence fields) {
  token_sequence out;
  for (auto f : gtl::split_commas(fields))
    out = out + tokenize("auto get_" + source_text_of(f) + "() const { return ") +
          f + tokenize("; }");
  return out;
}
// Read-only operations.
@impl std::string describe(token_sequence s) {
  std::string out = std::to_string(s.size()) + ":";
  for (token t : s) {
    switch (token_kind_of(t)) {
    case token_kind::identifier:
      out += "id(" + identifier_of(t) + ")";
      break;
    case token_kind::punctuator:
      out += "p(" + symbol_of(punctuator_of(t)) + ")";
      break;
    default:
      out += "other(" + display_string_of(t) + ")";
    }
  }
  return out;
}
@impl bool operations(token_sequence s) {
  return s.subseq(1, 1) == tokenize("+") && s[0] == s.front() &&
         s.back() == id("b") && !s.empty() && token_sequence{}.empty() &&
         (s.end() - s.begin()) == 3 && s == tokenize("a + b") &&
         !(s == tokenize("a + c")) && token_sequence(id("x", 1)) == tokenize("x1") &&
         // Integer pieces at their own width, also 128 bits and wider.
         token_sequence(id("x", (unsigned __int128)1 << 100)) ==
             tokenize("x1267650600228229401496703205376") &&
         tokenize(-((__int128)1 << 90), ";") ==
             tokenize("-1237940039285380274899124224;") &&
         tokenize(~(unsigned __int128)0) ==
             tokenize("340282366920938463463374607431768211455") &&
         tokenize(-((_BitInt(200))1 << 150)) ==
             tokenize("-1427247692705959881058285969449495136382746624") &&
         token_sequence(id("x", ~(unsigned _BitInt(200))0)) ==
             tokenize("x1606938044258990275541962092341162602522202993782792835301375") &&
         gtl::split_commas(tokenize("A<b, c>")).size() == 2 &&
         gtl::split_commas(tokenize("A<b, c>"), {.angle_brackets = true}).size() == 1;
}
@impl token_sequence built() {
  token_sequence s = tokenize("int v = ", 4, ";");
  s += str_lit("text");
  return s;
}
// A token holding an entity gives it as a native::info.
@impl std::string entity(token_sequence s) {
  token t = s[0];
  if (!is_entity_token(t))
    return "not an entity";
  return display_string_of(entity_of(t));
}
// error_at on a token reports at that token in the program.
// A reflection among tokenize's pieces is one token, the one \(r) inserts
// (1.3); the strings around it are lexed on their own.
@impl token_sequence call_of(info r) { return tokenize("f(", r, ") + 1"); }
@impl bool call_entity(info r) {
  token_sequence s = tokenize("f(", r, ") + 1");
  return s.size() == 6 && is_entity_token(s[2]) && entity_of(s[2]) == r;
}
// is_joint (1.5): a>>b written together, > > apart (>> is one token).
@impl std::string joints(token_sequence s) {
  std::string out;
  for (token t : s)
    out += is_joint(t) ? "j" : "-";
  return out;
}
// note_at(s) alone writes the sequence itself as the note.
@impl int noted(token_sequence s) {
  error_at(s, "noted here");
  note_at(s);
  return 0;
}
@impl int check_fields(token_sequence fields) {
  for (auto f : gtl::split_commas(fields))
    if (source_text_of(f) == "bad")
      error_at(f, "no field named bad");
  return 0;
}
// <gtl/tokens> on native tokens (17.1).
@impl std::string gtl_helpers(token_sequence s) {
  std::string out = std::to_string(gtl::split_top_level(s, ",").size()) + "," +
                    std::to_string(gtl::find_top_level(s, "=>"));
  token hex = tokenize("0x10")[0];
  out += "," + gtl::spelling_of(hex) + "," + std::to_string(gtl::literal_value<int>(hex));
  out += "," + gtl::literal_value<std::string>(tokenize("\"a\\n\"")[0]);
  out += gtl::literal_value<double>(tokenize("2.5e1")[0]) == 25.0 &&
                 gtl::literal_value<float>(tokenize("0x1p-2f")[0]) == 0.25f &&
                 gtl::literal_value<int>(tokenize("'A'")[0]) == 65 &&
                 // As the compiler reads the literal: correctly rounded.
                 gtl::literal_value<double>(tokenize("0.1")[0]) == 0.1 &&
                 gtl::literal_value<long double>(tokenize("1.1L")[0]) == 1.1L &&
                 gtl::literal_value<double>(tokenize("1'000.5")[0]) == 1000.5 &&
                 gtl::literal_value<float>(tokenize("16777217.0")[0]) == 16777216.0f
             ? ",floats"
             : ",wrong floats";
  // Every arithmetic type and the literals of the extended floating types.
  out += gtl::literal_value<double>(tokenize("1.5f16")[0]) == 1.5 &&
                 gtl::literal_value<_Float16>(tokenize("0.25")[0]) == (_Float16)0.25 &&
                 gtl::literal_value<unsigned __int128>(tokenize("42ull")[0]) == 42 &&
                 gtl::literal_value<double>(tokenize("2.5q")[0]) == 2.5 &&
                 gtl::literal_value<unsigned _BitInt(200)>(tokenize(
                     "0x1FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFF__uwb")[0]) ==
                     ((unsigned _BitInt(200))1 << 193) - 1 &&
                 gtl::literal_value<__int128>(tokenize("170141183460469231731687303715884105727__wb")[0]) ==
                     (__int128)(~(unsigned __int128)0 >> 1)
             ? ",f16"
             : ",wrong f16";
  gtl::token_cursor c(s);
  c.next();
  out += c.accept("(") ? ",accepted" : ",not accepted";
  out += "," + gtl::spelling_of(c.peek());
  try {
    (void)gtl::literal_value<char>(tokenize("300")[0]);
  } catch (const exception &e) {
    out += std::string_view(e.what()).find("does not fit the type") != std::string_view::npos
               ? std::string(",does not fit")
               : std::string(",") + e.what();
  }
  return out;
}
@impl int cursor_error(token_sequence s) {
  gtl::token_cursor c(s);
  c.expect("(", "expected (");
  return 0;
}
// Text from somewhere else: its position (spec 1.3). The reflection piece
// stands at 4:10, the text after it goes on from there.
@impl token_sequence originated(info r) {
  return tokenize(text_origin{"rows.def", 4, 2}, "int r", 1, " = ", r,
                  " +\n  boom;");
}
// A sequence kept past its call throws native::exception when used.
@impl std::string keep(token_sequence s) {
  static token_sequence saved;
  static bool has = false;
  if (!has) {
    saved = s;
    has = true;
    return "kept";
  }
  try {
    return std::to_string(saved.size());
  } catch (const exception &e) {
    return e.what();
  }
}
} // namespace gen

//--- main.cpp
#include <concepts>
#include <meta>
#include <string>

consteval std::meta::decorator_result nc(std::meta::info f) {
  return std::meta::native_consteval_as(f, "");
}

namespace gen {
@nc consteval std::meta::token_sequence getters(std::meta::token_sequence);
@nc consteval std::string describe(std::meta::token_sequence);
@nc consteval bool operations(std::meta::token_sequence);
@nc consteval std::meta::token_sequence built();
@nc consteval std::string entity(std::meta::token_sequence);
@nc consteval int check_fields(std::meta::token_sequence);
@nc consteval int noted(std::meta::token_sequence);
@nc consteval std::string joints(std::meta::token_sequence);
@nc consteval std::meta::token_sequence call_of(std::meta::info);
@nc consteval bool call_entity(std::meta::info);
@nc consteval std::string keep(std::meta::token_sequence);
@nc consteval std::string gtl_helpers(std::meta::token_sequence);
@nc consteval int cursor_error(std::meta::token_sequence);
@nc consteval std::meta::token_sequence originated(std::meta::info);
} // namespace gen
#ifdef ORIGIN
int origin_x;
consteval { std::meta::queue_injection(gen::originated(^^origin_x)); }
#endif

struct P {
  int x, y;
  consteval { std::meta::queue_injection(gen::getters(^^{ x, y })); }
};
static_assert(requires(const P p) { { p.get_x() } -> std::same_as<int>; p.get_y(); });

static_assert(gen::describe(^^{ f(a) }) == "4:id(f)p(()id(a)p())");
static_assert(gen::operations(^^{ a + b }));
static_assert(gen::built() == ^^{ int v = 4; "text" });

struct Row {};
static_assert(gen::entity(^^{ \(^^Row) }) == "Row");
static_assert(gen::entity(^^{ Row }) == "not an entity");
constexpr int n = 0;
static_assert(gen::call_of(^^n) == ^^{ f(\(^^n)) + 1 });
static_assert(gen::call_of(^^Row) != ^^{ f(Row) + 1 });
static_assert(gen::call_entity(^^Row));
static_assert(gen::joints(^^{ a>>b > > c }) == "jj----");

constexpr int checked = gen::check_fields(^^{ x, bad, y }); // expected-error {{no field named bad}}
constexpr int noted = gen::noted(^^{ a + b }); // expected-error {{noted here}} expected-note {{a + b}}

static_assert(gen::gtl_helpers(^^{ f(a, b), [c, d], e => g }) ==
              "3,14,0x10,16,a\n,floats,f16,accepted,a,does not fit");
constexpr int cursor = gen::cursor_error(^^{ x }); // expected-error {{expected (}}

static_assert(gen::keep(^^{ a b }) == "kept");
static_assert(gen::keep(^^{ c }) ==
              "a std::meta::native::token_sequence used after the native call that obtained it ended");
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile gen.cppm -o gen.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c gen.pcm -o gen.o
// RUN: %clangxx %{cxx-stdlib} -shared gen.o -o libgen%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-calls=in-process -fnative-module-file=gen.pcm \
// RUN:   -fnative-macro-lib=./libgen%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-calls=isolated -fnative-module-file=gen.pcm \
// RUN:   -fnative-macro-lib=./libgen%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -Xclang -verify main.cpp
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-calls=in-process -fnative-module-file=gen.pcm \
// RUN:   -fnative-macro-lib=./libgen%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -DORIGIN main.cpp 2>&1 | FileCheck %s --check-prefix=ORIGIN
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-calls=isolated -fnative-module-file=gen.pcm \
// RUN:   -fnative-macro-lib=./libgen%pluginext -fnative-cache-path=%t/cache \
// RUN:   -fsyntax-only -DORIGIN main.cpp 2>&1 | FileCheck %s --check-prefix=ORIGIN
