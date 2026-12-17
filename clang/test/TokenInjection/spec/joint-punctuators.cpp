// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s

// recon/spec/behavior.md 1.5 (std::meta::is_joint) and 17.1 (gtl matches
// punctuators by their characters).
#include <meta>
#include <gtl/tokens>
using seq = std::meta::token_sequence;
using std::meta::is_joint;
using std::meta::tokenize;
constexpr seq ab = ^^{ a+b };

// 1.5: lexing stays maximal munch; is_joint tells > > written together.
static_assert(^^{ a >> b }.size() == 3 && ^^{ a > > b }.size() == 4);
static_assert(^^{ a >> b } != ^^{ a > > b });
static_assert(is_joint(^^{ x>y }[0]) && !is_joint(^^{ x > y }[0]));
static_assert(!is_joint((^^{ > } + ^^{ > })[0]));
static_assert(is_joint(^^{ x>y }[1]));
static_assert(!is_joint(^^{ x>y }[2]));                 // the last token
static_assert(!is_joint(^^{ a/**/b }[0]));              // a comment between
static_assert(!is_joint(^^{ a
                            b }[0]));                   // a line break
// tokenize: as the string is written.
static_assert(is_joint(tokenize("x>y")[0]) && !is_joint(tokenize("x > y")[0]));
static_assert(is_joint(tokenize("a+", "b")[1]));        // pieces are one text
static_assert(is_joint(tokenize("f(", ^^ab, ")")[0]) &&    // a reflection piece
              !is_joint(tokenize("f(", ^^ab, ")")[1]) &&   // is joint to nothing
              !is_joint(tokenize("f(", ^^ab, ")")[2]));
// Interpolation: never joint across it; its own tokens stay as they were.
static_assert(!is_joint(^^{ x\(ab)z }[0]) && !is_joint(^^{ x\(ab)z }[3]));
static_assert(is_joint(^^{ x \(ab) z }[1]) && is_joint(^^{ x \(ab) z }[2]));
static_assert(!is_joint(^^{ x \(ab) z }[3]));
// A slice keeps whether its tokens are joint; + does not join.
static_assert(is_joint(^^{ x>y }.subseq(0, 2)[0]));
static_assert(!is_joint((^^{ x>y }.subseq(0, 1) + ^^{ y })[0]));

// 17.1: the spec examples.
static_assert(gtl::find_top_level(^^{ x >> y }, ">") == 1);      // the first half of >>
static_assert(gtl::find_top_level(^^{ x >>= y }, ">>") == 1);
static_assert(gtl::find_top_level(^^{ x > > y }, ">>") == 4);    // not joint: not found
// Joint punctuators match together, spaced or +-joined ones do not; one >
// token does not match ">>".
static_assert(gtl::find_top_level(^^{ a +- b }, "+-") == 1);
static_assert(gtl::find_top_level(^^{ a + - b }, "+-") == 4);
static_assert(gtl::find_top_level(tokenize("x>") + tokenize(">y"), ">>") == 4);
static_assert(gtl::find_top_level(^^{ a > b }, ">>") == 3);
// >>=: its first part, all of it, not more.
static_assert(gtl::find_top_level(^^{ x >>= y }, ">") == 1);
static_assert(gtl::find_top_level(^^{ x >>= y }, ">>=") == 1);
static_assert(gtl::find_top_level(^^{ x >>= y }, ">>==") == 3);
static_assert(gtl::find_top_level(^^{ x >>= y }, "=") == 3);     // not inside: only its start
static_assert(gtl::find_top_level(^^{ x >= y }, ">=") == 1);
// :: and :
static_assert(gtl::find_top_level(^^{ a::b ? c : d }, ":") == 1);   // the first half of ::
static_assert(gtl::find_top_level(^^{ a : b }, "::") == 3);
static_assert(gtl::find_top_level(^^{ a::b }, "::") == 1);
// Digraphs: the characters of their punctuator.
static_assert(gtl::find_top_level(^^{ a <: 1 :> }, "[") == 1);
static_assert(gtl::find_top_level(^^{ a [ 1 ] }, "<:") == 1);
static_assert(gtl::find_top_level(^^{ f(<: , :>), x }, ",") == 6); // <: :> are brackets
// < and > are never brackets.
static_assert(gtl::find_top_level(^^{ map<int, int> x, y }, ",") == 3);
// Identifiers and literals still match whole.
static_assert(gtl::find_top_level(^^{ a and b }, "and") == 1);
static_assert(gtl::find_top_level(^^{ a and b }, "&") == 3);       // `and` is matched as a whole
static_assert(gtl::find_top_level(^^{ ab a }, "a") == 1);

// split_top_level: a match inside a token leaves the rest of it.
consteval bool split_ok() {
  auto p = gtl::split_top_level(^^{ a >> b }, ">");
  if (p.size() != 3 || p[0] != ^^{ a } || !p[1].empty() || p[2] != ^^{ b })
    return false;
  // x | (empty: between the two >) | = y
  auto q = gtl::split_top_level(^^{ x >>= y }, ">");
  return q.size() == 3 && q[0] == ^^{ x } && q[1].empty() && q[2] == ^^{ = y };
}
static_assert(split_ok());
consteval bool split_colons() {
  auto p = gtl::split_top_level(^^{ a::b }, ":");
  return p.size() == 3 && p[0] == ^^{ a } && p[1].empty() && p[2] == ^^{ b };
}
static_assert(split_colons());

// token_cursor: accepting > at >> consumes half and leaves > current.
consteval bool cursor_ok() {
  gtl::token_cursor c(^^{ V<V<int>> x });
  if (!c.accept("V") || !c.accept("<") || !c.accept("V") || !c.accept("<") ||
      !c.accept("int"))
    return false;
  if (!c.is(">") || !c.is(">>"))
    return false;
  if (!c.accept(">"))
    return false;
  if (c.peek() != ^^{ > }[0] || !c.is(">") || c.is(">>"))
    return false;
  if (!c.accept(">") || !c.is("x"))
    return false;
  return c.next() == ^^{ x }[0] && c.at_end();
}
static_assert(cursor_ok());
consteval bool cursor_expect() {
  gtl::token_cursor c(^^{ a >>= b });
  c.next();
  return c.expect(">", "") && c.expect(">=", "") && c.accept("b") && c.at_end();
}
static_assert(cursor_expect());
consteval bool cursor_until() {
  gtl::token_cursor c(^^{ x >> y , z });
  seq s = c.until_top_level(">");
  return s == ^^{ x } && c.accept(">") && c.is(">") && c.until_top_level(",") == ^^{ > y };
}
static_assert(cursor_until());

// expected-no-diagnostics
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
