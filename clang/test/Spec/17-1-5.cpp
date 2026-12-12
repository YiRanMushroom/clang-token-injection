// recon/spec/behavior.md 17.1, example 5: the members of gtl::token_cursor (the example is the synopsis; checked against the library).

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

#include <concepts>
#include <gtl/tokens>
#include <string_view>
#include <type_traits>
using namespace std::meta;

// struct token_cursor {
//   consteval explicit token_cursor(token_sequence s);
static_assert(std::is_constructible_v<gtl::token_cursor<token_sequence>, token_sequence>);
static_assert(!std::is_convertible_v<token_sequence, gtl::token_cursor<token_sequence>>);

consteval bool members() {
  std::string_view sp = "=>";
  std::size_t n = 1;
  gtl::token_cursor c(^^{ k => (v, w), x });
  const auto &cc = c;
  //   consteval bool at_end() const;
  static_assert(std::same_as<decltype(cc.at_end()), bool>);
  //   consteval token peek(size_t ahead = 0) const;
  static_assert(std::same_as<decltype(cc.peek()), token> && std::same_as<decltype(cc.peek(n)), token>);
  //   consteval token next();
  static_assert(std::same_as<decltype(c.next()), token>);
  //   consteval bool is(std::string_view spelling, size_t ahead = 0) const;
  static_assert(std::same_as<decltype(cc.is(sp)), bool> && std::same_as<decltype(cc.is(sp, n)), bool>);
  //   consteval bool accept(std::string_view spelling);
  static_assert(std::same_as<decltype(c.accept(sp)), bool>);
  //   consteval bool expect(std::string_view spelling, std::string_view msg);
  static_assert(std::same_as<decltype(c.expect(sp, sp)), bool>);
  //   consteval token_sequence until_top_level(std::string_view spelling);
  static_assert(std::same_as<decltype(c.until_top_level(sp)), token_sequence>);
  //   consteval void error_here(std::string_view msg) const;
  static_assert(std::same_as<decltype(cc.error_here(sp)), void>);

  if (cc.at_end() || !cc.is("k") || !cc.is("=>", 1) || cc.is("=>"))
    return false;
  // peek past the end: an empty token; is() false
  if (!cc.peek(100).is_empty() || cc.is("k", 100))
    return false;
  // next
  if (!c.next().is("k"))
    return false;
  // accept: next() if is(spelling)
  if (c.accept("k") || !c.is("=>"))        // not there: nothing taken
    return false;
  if (!c.accept("=>") || !c.is("("))       // there: taken
    return false;
  // until_top_level: up to it, not taking it
  if (c.until_top_level(",") != ^^{ (v, w) } || !c.is(","))
    return false;
  // expect: accept, ...
  if (!c.expect(",", "not reported") || !c.is("x"))
    return false;
  (void)c.next();
  return cc.at_end() && cc.peek().is_empty() && !cc.is("x");
}
static_assert(members());

// expect: ... else error_here(msg); error_here reports at the current token and evaluation goes on.
consteval int expect_fails() {
  gtl::token_cursor c(^^{ a
                          b });                    // expected-error {{expected a comma here}}
  (void)c.next();
  bool r = c.expect(",", "expected a comma here");
  return r ? 0 : c.is("b") ? 1 : 2;                // false, nothing taken, evaluation went on
}
consteval { if (expect_fails() != 1) throw 1; }
consteval {
  gtl::token_cursor c(^^{ a
                          b });                    // expected-error {{reported here}}
  (void)c.next();
  c.error_here("reported here");
}
