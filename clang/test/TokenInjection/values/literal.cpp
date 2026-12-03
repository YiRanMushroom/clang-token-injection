// Token sequence literals ^^{ ... } and their interpolations (T1-LIT).
//
// RUN: %clang_cc1 -std=c++26 -freflection -ftoken-injection -fcxx-exceptions -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// expected-no-diagnostics

#include <meta>

using namespace std::meta;

// The tokens between the outer braces, never parsed; braces balance, other
// brackets need not; whitespace and comments are dropped.
static_assert(^^{}.size() == 0);
static_assert(^^{ /* nothing */ } == token_sequence());
static_assert(^^{ a + b } == tokenize("a + b"));
static_assert(^^{ { } }.size() == 2);
static_assert(^^{ struct S { int x; }; }.size() == 8);
static_assert(^^{ ) ] [ ( }.size() == 4);
static_assert(^^{ no_such_name class return 1 2 }.size() == 5);
static_assert(^^ { a } == ^^{a});
static_assert(^^{ >> }.size() == 1);
static_assert(^^{ "a" "b" }.size() == 2);
constexpr token_sequence ab = ^^{ a b };
static_assert(ab[1] == id("b"));

// \(e) and its spellings ${e} and $name.
constexpr int n = 3;
constexpr int nx = 7;
static_assert(^^{ x \(n) } != ^^{ x 3 }); // a value token is bound
static_assert(^^{ x \(n) } == ^^{ x \(3) });
static_assert(^^{ x \(n) } == ^^{ x ${n} });
static_assert(^^{ x \(n) } == ^^{ x $n });
static_assert(^^{ $nx } == ^^{ \(7) });
static_assert(^^{ $n x } == ^^{ \(3) x });
static_assert(^^{ $n$nx$n }.size() == 3);
static_assert(^^{ $n$nx } == ^^{ \(3) \(7) });
static_assert(^^{ ${ab.size()} } == ^^{ \(2uz) });
static_assert(^^{ [ $ab ] } == ^^{ [ a b ] });
static_assert(^^{ \(ab) . size ( ) } == ^^{ $ab.size() });
static_assert(is_value_token(^^{ \(n) }[0]));
static_assert(is_entity_token(^^{ \(^^int) }[0]));
static_assert(^^{ \(id("name")) } == ^^{ name });
static_assert(^^{ l \(operators::op_pipe) r } == ^^{ l | r });
static_assert(^^{ \(punctuator::comma) } == ^^{ , });
static_assert(^^{ \("text") } == ^^{ "text" });

// \tokens(e) and \id(args).
static_assert(^^{ \tokens(ab) c } == ^^{ a b c });
static_assert(^^{ \tokens(^^{}) } == ^^{});
static_assert(^^{ int \id("v", 2) ; } == ^^{ int v2 ; });

// \$name is the identifier '$name'; \$ alone is '$'.
static_assert(^^{ \$n }.size() == 1);
static_assert(identifier_of(^^{ \$n }[0]) == "$n");
static_assert(identifier_of(^^{ \$a$b }[0]) == "$a$b");
static_assert(^^{ \$n } == ^^{ \(id("$n")) });
static_assert(^^{ \$ }.size() == 1);
static_assert(^^{ a$b }.size() == 1);

// Packs: \(p...) separated by commas, \(p...; sep) by sep.
template <int... Is> consteval token_sequence commas() {
  return ^^{ f(\(Is...)) };
}
static_assert(commas<>() == ^^{ f() });
static_assert(commas<1>() == ^^{ f(\(1)) });
static_assert(commas<1, 2, 3>() == ^^{ f(\(1), \(2), \(3)) });
template <int... Is> consteval token_sequence plus() {
  return ^^{ \(Is...; ^^{ + }) };
}
static_assert(plus<1, 2>() == ^^{ \(1) + \(2) });
static_assert(plus<>() == ^^{});
template <int... Is> consteval token_sequence ops() {
  return ^^{ \(Is...; operators::op_star) };
}
static_assert(ops<4, 5>() == ^^{ \(4) * \(5) });

// Evaluated on every evaluation, with the values of that evaluation.
consteval token_sequence local(int k) {
  auto name = id("v", k);
  return ^^{ int $name = $k; };
}
static_assert(local(2) == ^^{ int v2 = \(2); });
static_assert(local(2) != local(3));

// In templates: dependent interpolations.
template <class T> consteval token_sequence decl(T v) {
  return ^^{ \(^^T) x = \(v); };
}
static_assert(decl(1) == ^^{ \(^^int) x = \(1); });
static_assert(decl(1.5) != decl(1));

// A nested literal is copied as tokens with its interpolators; an
// interpolator with carets belongs to a literal further out.
consteval token_sequence gen(int k) {
  return ^^{ auto t = ^^{ \id("v", k) }; };
}
static_assert(gen(1) == gen(2));
static_assert(gen(1).size() == 14);
static_assert(^^{ ^^{ \(not_declared) } }.size() == 7);
consteval token_sequence both(int k) {
  return ^^{ \(k) ^^{ \(k) ^^{ \(k) } } \(k) };
}
static_assert(both(1) != both(2));
static_assert(both(1).size() == 16);
consteval token_sequence two(int v) {
  return ^^{ ^^{ ^^{ \^^(v) \^(w) \(u) } } };
}
static_assert(two(4).size() == 16);
consteval token_sequence three(int v) {
  return ^^{ ^^{ ^^{ ^^{ \^^^(v) } } } };
}
static_assert(three(4).size() == 10);
consteval token_sequence spell(token_sequence t) {
  return ^^{ ^^{ \^tokens(t) + \^id("a", 1) } };
}
static_assert(spell(^^{ x }) == ^^{ ^^{ x + a1 } });
consteval token_sequence inner_dollar() { return ^^{ ^^{ $n ${n} \$n } }; }
static_assert(inner_dollar().size() == 10);

// A literal in an interpolation is an ordinary nested expression.
static_assert(^^{ x \tokens(^^{ y z }) } == ^^{ x y z });
static_assert(^^{ \tokens(^^{ \tokens(^^{ deep }) }) } == ^^{ deep });

// The spacing of an interpolation is that of its interpolator.
static_assert(display_string_of(^^{ f(\(1)) }) == "f(1)");
static_assert(display_string_of(^^{ x , \(ab) }) == "x , a b");
