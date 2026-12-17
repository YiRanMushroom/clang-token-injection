// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec 17.1: <gtl/tokens>.

#include <gtl/tokens>
using namespace std::meta;

constexpr token_sequence t = ^^{ f(a, b), [c, d], e => g };
static_assert(gtl::split_top_level(t, ",").size() == 3);
static_assert(gtl::split_top_level(t, ",")[0] == ^^{ f(a, b) });
static_assert(gtl::split_top_level(t, ",")[1] == ^^{ [c, d] });
static_assert(gtl::split_top_level(t, ",")[2] == ^^{ e => g });
static_assert(gtl::find_top_level(t, "=>") == 14);
static_assert(gtl::find_top_level(^^{ (a => b) }, "=>") == 6);
// A spelling of several tokens matches them in a row; the result is the index
// of the first.
static_assert(gtl::find_top_level(^^{ a = b => c }, "=>") == 3);
static_assert(gtl::find_top_level(^^{ a = > b }, "=>") == 4); // = > not joint
static_assert(gtl::find_top_level(^^{ a = b > c }, "=>") == 5);
static_assert(gtl::split_top_level(^^{ a => b => (c => d) }, "=>").size() == 3);
static_assert(gtl::split_top_level(^^{ a => b => (c => d) }, "=>")[1] == ^^{ b });
static_assert(gtl::split_top_level(^^{ a => b => (c => d) }, "=>")[2] == ^^{ (c => d) });
static_assert(gtl::split_top_level(^^{ a => }, "=>").size() == 2);
static_assert(gtl::split_top_level(^^{}, ",").empty());
static_assert(gtl::split_top_level(^^{ a, }, ",").size() == 2);
static_assert(gtl::split_top_level(^^{ a, }, ",")[1].empty());
static_assert(gtl::split_top_level(^^{ a :: b :: c }, "::").size() == 3);
static_assert(gtl::find_top_level(^^{ { x ; } ; }, ";") == 4);

// spelling_of: as written, also from tokenize and interpolation.
static_assert(gtl::spelling_of(^^{ 3.5 }[0]) == "3.5");
static_assert(gtl::spelling_of(^^{ 0x10 }[0]) == "0x10");
static_assert(gtl::spelling_of(^^{ "a\n" }[0]) == "\"a\\n\"");
static_assert(gtl::spelling_of(^^{ "a\n" }[0]) == R"("a\n")");
static_assert(gtl::spelling_of(^^{ 1'000ull }[0]) == "1'000ull");
static_assert(gtl::spelling_of(tokenize("1.50f")[0]) == "1.50f");
static_assert(gtl::spelling_of(^^{ <: :> }[0]) == "<:");
static_assert(gtl::spelling_of(^^{ name }[0]) == "name");
constexpr int k = 3;
static_assert(gtl::spelling_of(^^{ \(reflect_constant(k)) }[0]) ==
              "std::meta::reflect_constant(3)");
static_assert(gtl::spelling_of(^^{ \(^^int) }[0]) == "^^int");

// literal_value.
static_assert(gtl::literal_value<int>(^^{ 0x10 }[0]) == 16);
static_assert(gtl::literal_value<double>(^^{ 3.5 }[0]) == 3.5);
static_assert(gtl::literal_value<std::string>(^^{ "a\n" }[0]) == "a\n");
static_assert(gtl::literal_value<std::string>(^^{ u8"x\x41" }[0]) == "xA");
static_assert(gtl::literal_value<std::string>(^^{ R"(a\n)" }[0]) == "a\\n");
static_assert(gtl::literal_value<long long>(^^{ 1'000'000'000'000 }[0]) == 1000000000000);
static_assert(gtl::literal_value<unsigned char>(^^{ 255 }[0]) == 255);
static_assert(gtl::literal_value<char>(^^{ 'a' }[0]) == 'a');
static_assert(gtl::literal_value<char>(^^{ '"' }[0]) == '"');
static_assert(gtl::literal_value<char>(^^{ '\n' }[0]) == '\n');
static_assert(gtl::literal_value<char32_t>(^^{ U'\U0001F600' }[0]) == U'\U0001F600');
static_assert(gtl::literal_value<int>(^^{ 'a' }[0]) == 97);
static_assert(gtl::literal_value<bool>(^^{ true }[0]));
static_assert(!gtl::literal_value<bool>(^^{ false }[0]));
static_assert(gtl::literal_value<float>(^^{ 0.5f }[0]) == 0.5f);
static_assert(gtl::literal_value<double>(^^{ 2 }[0]) == 2.0);
static_assert(gtl::literal_value<int>(^^{ \(reflect_constant(k)) }[0]) == 3);

constexpr int e1 = gtl::literal_value<int>(^^{ x }[0]);         // expected-error {{constant expression}} expected-note@*:* {{not an integer, floating, character or boolean literal}}
constexpr char e2 = gtl::literal_value<char>(^^{ 300 }[0]);     // expected-error {{constant expression}} expected-note@*:* {{does not fit}}
constexpr int e3 = gtl::literal_value<int>(^^{ 3.5 }[0]);       // expected-error {{constant expression}} expected-note@*:* {{does not fit}}
constexpr unsigned e4 = gtl::literal_value<unsigned>(^^{ -1 }[1]);   // OK: 1
static_assert(e4 == 1);
constexpr int e5 = gtl::literal_value<std::string>(^^{ 1 }[0]).size();  // expected-error {{constant expression}} expected-note@*:* {{not an ordinary or UTF-8 string literal}}
constexpr float e6 = gtl::literal_value<float>(^^{ 1e300 }[0]); // expected-error {{constant expression}} expected-note@*:* {{does not fit}}

// token_cursor.
consteval token_sequence pair_impl(token_sequence args) {
  gtl::token_cursor c(args);
  auto k = c.until_top_level("=>");
  if (!c.expect("=>", "pair!: expected '=>'"))
    return ^^{ 0 };
  auto v = c.until_top_level(",");
  return ^^{ std::pair(\(k), \(v)) };
}
static_assert(pair_impl(^^{ f(1, 2) => 3 }) == ^^{ std::pair(f(1, 2), 3) });

consteval bool walk() {
  gtl::token_cursor c(^^{ a + ( b => c ) , d });
  if (c.at_end() || !c.is("a") || !c.is("+", 1) || c.is("b", 1))
    return false;
  if (gtl::spelling_of(c.next()) != "a" || !c.accept("+") || c.accept("+"))
    return false;
  if (c.until_top_level(",") != ^^{ ( b => c ) } || !c.accept(","))
    return false;
  if (gtl::spelling_of(c.peek()) != "d" || c.is("d", 1))
    return false;
  (void)c.next();
  return c.at_end() && !c.is("d") && c.until_top_level(",").empty();
}
static_assert(walk());

consteval bool walk_multi() {
  gtl::token_cursor c(^^{ k => v :: w });
  if (!c.is("=>", 1) || c.is("=>") || !c.is("=> v ::", 1) || !c.is("=> v :", 1) || c.is("=> v : :", 1))
    return false;
  (void)c.next();
  if (c.accept("= <") || !c.accept("=>") || gtl::spelling_of(c.peek()) != "v")
    return false;
  if (c.until_top_level("::") != ^^{ v } || !c.expect("::", "x"))
    return false;
  return !c.is("w w") && c.accept("w") && c.at_end();
}
static_assert(walk_multi());

consteval token_sequence bad_impl(token_sequence args) {
  gtl::token_cursor c(args);
  (void)c.next();
  if (!c.expect("=>", "pair!: expected '=>'"))  // reports and goes on
    return ^^{ 0 };
  return args;
}
consteval token_sequence eof_impl(token_sequence args) {
  gtl::token_cursor c(args);
  c.until_top_level(",");
  c.error_here("at the end");
  return ^^{ 0 };
}
consteval { (void)bad_impl(^^{ k : v }); }       // expected-error {{pair!: expected '=>'}}
consteval { (void)eof_impl(^^{ k v }); }         // expected-error {{at the end}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
