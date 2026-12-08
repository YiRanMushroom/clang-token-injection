// Token sequences through <meta> without token sequence literals (T1-OPS):
// tokenize, id, str_lit, the token_sequence members, the token queries,
// display_string_of, list_builder and the interpolation entry points that a
// literal ^^{ } uses (__interp, __interp_list, __tokens_literal).
//
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fcxx-exceptions -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// expected-no-diagnostics

#include <meta>

using namespace std::meta;

constexpr token_sequence ab = tokenize("a + b");

// A value token, as the native interface makes one: \( ) takes no plain
// values (GCC 70a151375c7), so the builtin itself.
template <class T> consteval token_sequence vt(T v) {
  return token_sequence(__token_tag(), __builtin_ti_token_seq(4, v));
}

// Size and element access.
static_assert(ab.size() == 3);
static_assert(!ab.empty() && token_sequence().empty());
static_assert(ab[0] == id("a"));
static_assert(ab[1] == tokenize("+"));
static_assert(ab.front() == id("a") && ab.back() == id("b"));
static_assert(tokenize("a >> b").size() == 3);
static_assert(tokenize("a > > b").size() == 4);
static_assert(tokenize("\"a\" \"b\"").size() == 2);

// Equality: tokens in order; whitespace does not matter; numbers by value
// and type; alternative tokens differ from their primary spelling.
static_assert(ab == tokenize("a", " + ", "b"));
static_assert(ab == tokenize("a+b"));
static_assert(ab != tokenize("a + b ;"));
static_assert(ab != tokenize("b + a"));
static_assert(tokenize("0x10") == tokenize("16"));
static_assert(tokenize("1") != tokenize("1u"));
static_assert(tokenize("1.0") != tokenize("1.0f"));
static_assert(tokenize("and") == tokenize("&&"));   // R1
static_assert(tokenize("x", 1) == id("x1"));

// subseq clamps its count.
static_assert(ab.subseq(1) == tokenize("+ b"));
static_assert(ab.subseq(1, 1) == tokenize("+"));
static_assert(ab.subseq(3).empty());
static_assert(ab.subseq(0, 3) == ab);
consteval bool subseq_past_end_throws() {   // R5: the end is not clamped
  try { (void)ab.subseq(0, 100); } catch (const std::meta::exception &) { return true; }
  return false;
}
static_assert(subseq_past_end_throws());

// Concatenation, never pasting.
static_assert(ab + ab == tokenize("a + b a + b"));
static_assert(id("x") + ab == tokenize("x a + b"));
static_assert(ab + id("x") == tokenize("a + b x"));
static_assert((tokenize("+") + tokenize("+")).size() == 2);
consteval token_sequence twice(token_sequence s) {
  s += s;
  return s;
}
static_assert(twice(ab) == tokenize("a+b a+b"));
consteval bool build() {
  token_sequence s;
  for (int i = 0; i < 100; ++i)
    s += id("x", i);
  token_sequence early = s.subseq(0, 10);
  s += ab;
  return s.size() == 103 && s[42] == id("x42") && early.size() == 10 &&
         early[9] == id("x9");
}
static_assert(build());

// Iteration.
consteval unsigned count_identifiers(token_sequence s) {
  unsigned n = 0;
  for (token t : s)
    n += token_kind_of(t) == token_kind::identifier;
  return n;
}
static_assert(count_identifiers(ab) == 2);
static_assert(ab.end() - ab.begin() == 3);
static_assert(ab.begin()[2] == id("b"));
static_assert(token_sequence{id("a"), tokenize("+")[0], id("b")} == ab);

// token_kind_of.
static_assert(token_kind_of(id("final")) == token_kind::identifier);
static_assert(token_kind_of(tokenize("int")[0]) == token_kind::keyword);
static_assert(token_kind_of(tokenize("and")[0]) == token_kind::keyword);
static_assert(token_kind_of(tokenize("42_km")[0]) == token_kind::literal);
static_assert(token_kind_of(str_lit("a")) == token_kind::literal);
static_assert(token_kind_of(tokenize(7, "ull")[0]) == token_kind::literal);
static_assert(token_kind_of(tokenize("<=>")[0]) == token_kind::punctuator);
static_assert(token_kind_of(tokenize("^^")[0]) == token_kind::punctuator);
static_assert(token_kind_of(vt(42)[0]) == token_kind::annotation);
static_assert(token_kind_of(__interp(reflect_constant(42))[0]) ==
              token_kind::annotation);
static_assert(token_kind_of(__interp(^^int)[0]) == token_kind::annotation);
static_assert(token_kind_of(__interp(operators::op_plus)[0]) ==
              token_kind::punctuator);

// Operators and punctuators.
static_assert(operator_of(tokenize("+")[0]) == operators::op_plus);
static_assert(operator_of(tokenize("bitor")[0]) == operators::op_pipe);
static_assert(operator_of(tokenize("new")[0]) == operators::op_new);
static_assert(operator_of(tokenize(",")[0]) == operators::op_comma);
static_assert(punctuator_of(tokenize("<:")[0]) == punctuator::left_square);
static_assert(punctuator_of(tokenize("::")[0]) == punctuator::colon_colon);
static_assert(punctuator_of(tokenize("and")[0]) == punctuator::amp_amp);
static_assert(symbol_of(punctuator::spaceship) == "<=>");
static_assert(symbol_of(punctuator::hash_hash) == "##");
static_assert(__interp(operators::op_plus) == tokenize("+"));
static_assert(__interp(operators::op_array_new) == tokenize("new[]"));
static_assert(__interp(operators::op_parentheses) == tokenize("()"));
static_assert(__interp(punctuator::arrow_star) == tokenize("->*"));
static_assert(identifier_of(id("p", 0)) == "p0");
static_assert(identifier_of(id("$x")) == "$x");

// Value tokens and entity tokens.
static_assert(vt(42).size() == 1);
static_assert(vt(-42).size() == 1);
static_assert(vt(42) == vt(40 + 2));
static_assert(vt(42) != tokenize("42"));
static_assert(vt(42) != vt(42u));
static_assert(vt(true) != vt(1));
static_assert(vt('c') != vt(99));
static_assert(vt(1.5) == vt(1.5));
enum E { e0, e1 };
static_assert(vt(e1) == vt(e1) && vt(e1) != vt(1));
// A constant is interpolated as its reflection: an entity token
// (GCC 70a151375c7).
static_assert(__interp(reflect_constant(42)).size() == 1);
static_assert(__interp(reflect_constant(42)) ==
              __interp(reflect_constant(40 + 2)));
static_assert(__interp(reflect_constant(42)) != vt(42));
static_assert(__interp(reflect_constant(42)) !=
              __interp(reflect_constant(42u)));
static_assert(is_entity_token(__interp(reflect_constant(7))[0]));
static_assert(!is_value_token(__interp(reflect_constant(7))[0]));
static_assert(entity_of(__interp(reflect_constant(7))[0]) ==
              reflect_constant(7));
static_assert(__interp(^^int) == __interp(^^int));
static_assert(__interp(^^int) != __interp(^^long));
static_assert(__interp(^^int) != tokenize("int"));
static_assert(__interp(info{}).size() == 1);
static_assert(is_entity_token(__interp(^^int)[0]));
static_assert(!is_value_token(__interp(^^int)[0]));
static_assert(is_value_token(vt(7)[0]));
static_assert(!is_entity_token(tokenize("x")[0]));
static_assert(entity_of(__interp(^^int)[0]) == ^^int);
static_assert(constant_of(vt(7)[0]) == constant_of(vt(3 + 4)[0]));
static_assert(constant_of(vt(7)[0]) != constant_of(vt(8)[0]));

// Strings become string literal tokens.
static_assert(__interp(str_lit("a\"b\n")) == tokenize("\"a\\\"b\\n\""));
static_assert(str_lit("a", 1) == tokenize("\"a1\""));
static_assert(str_lit() == tokenize("\"\""));
static_assert(str_lit(u8"x") == tokenize("\"x\""));

// display_string_of: spaces where the source had them or where needed.
static_assert(display_string_of(tokenize("f(a, b)")) == "f(a, b)");
static_assert(display_string_of(tokenize("a+b")) == "a+b");
static_assert(display_string_of(tokenize("+") + tokenize("+")) == "+ +");
// The first token of lexed text keeps the whitespace before it (as GCC).
static_assert(display_string_of(tokenize("x") + tokenize(" = y")) == "x = y");
static_assert(display_string_of(tokenize("x") + tokenize("= y")) == "x= y");
static_assert(display_string_of(tokenize(" a  b")) == "a b");
static_assert(display_string_of(token_sequence() + id("a") + id("b")) == "a b");
static_assert(display_string_of(vt(42)) == "42");
static_assert(display_string_of(__interp(reflect_constant(42))) ==
              "std::meta::reflect_constant(42)");
static_assert(display_string_of(__interp(reflect_constant(u8'b'))) ==
              "std::meta::reflect_constant(u8'b')");
static_assert(display_string_of(__interp(reflect_constant(L'c'))) ==
              "std::meta::reflect_constant(L'c')");
static_assert(display_string_of(__interp(reflect_constant(1.5))) ==
              "std::meta::reflect_constant(1.5e+0)");
static_assert(display_string_of(str_lit("a", 1)) == "\"a1\"");
static_assert(display_string_of(id("p", 0)) == "p0");
static_assert(display_string_of(__interp(^^int)) == "^^int");
static_assert(display_string_of(token_sequence()) == "");
static_assert(tokenize(display_string_of(tokenize("x->*y += 1.5e3f"))) ==
              tokenize("x->*y += 1.5e3f"));

// The pieces of a literal: \(p...), \(p...; sep), \(s).
static_assert(__interp_comma(^^int, ^^long) ==
              __interp(^^int) + tokenize(",") + __interp(^^long));
static_assert(__interp_comma().empty());
static_assert(__interp_comma(ab) == ab);
static_assert(__interp_list(punctuator::semicolon, ab, ab) ==
              tokenize("a + b ; a + b"));
static_assert(__interp_list(tokenize("||"), id("x"), id("y")) ==
              tokenize("x || y"));
static_assert(__tokens_literal(__builtin_ti_token_seq(0, ab)) == ab);

// list_builder: the delimiter only between pieces that are not empty.
consteval token_sequence build_list() {
  list_builder lb(tokenize(","));
  lb += ab;
  lb += token_sequence();
  lb += id("c");
  return lb;
}
static_assert(build_list() == tokenize("a + b , c"));

// Violated preconditions throw std::meta::exception.
template <class F> consteval bool throws(F f) {
  try {
    f();
    return false;
  } catch (const std::meta::exception &) {
    return true;
  }
}
static_assert(throws([] { (void)ab[3]; }));
static_assert(throws([] { (void)token_sequence().front(); }));
static_assert(throws([] { (void)token_sequence().back(); }));
static_assert(throws([] { (void)ab.subseq(4); }));
static_assert(throws([] { (void)identifier_of(tokenize("int")[0]); }));
static_assert(throws([] { (void)operator_of(tokenize("(")[0]); }));
static_assert(throws([] { (void)punctuator_of(id("x")); }));
static_assert(throws([] { (void)entity_of(vt(1)[0]); }));
static_assert(throws([] { (void)constant_of(__interp(^^int)[0]); }));
static_assert(!throws([] { (void)ab[2]; }));

// The splice delimiters [: and :] (R2A tokens) are punctuators without a
// std::meta::punctuator enumerator, as in the GCC fork: punctuator_of throws.
// "[ :" stays two tokens.
static_assert(tokenize("[:r:]").size() == 3);
static_assert(token_kind_of(tokenize("[:r:]")[0]) == token_kind::punctuator);
static_assert(token_kind_of(tokenize("[:r:]")[2]) == token_kind::punctuator);
static_assert(throws([] { (void)punctuator_of(tokenize("[:")[0]); }));
static_assert(throws([] { (void)punctuator_of(tokenize(":]")[0]); }));
static_assert(tokenize("a[ :b]").size() == 5);
