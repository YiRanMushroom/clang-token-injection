// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec 3.9: preprocessor macros from code.
#include <meta>
#include <gtl/preprocessor>
#include <string>
#include <string_view>
using seq = std::meta::token_sequence;
using namespace std::meta;
using std::meta::tokenize;

consteval std::string itos(int n) {
  std::string s;
  do { s.insert(s.begin(), char('0' + n % 10)); n /= 10; } while (n);
  return s;
}

// Kinds.
constexpr auto bad1 = std::meta::macro_definitions_of(^^int);  // expected-error {{cannot pass a type to 'macro_definitions_of': it takes a preprocessor context or 'std::meta::info{}'}}
constexpr auto bad2 = std::meta::preprocessor_definitions(     // expected-error {{cannot pass a preprocessor context to 'preprocessor_definitions': it takes macro definitions or 'std::meta::info{}'}}
                        std::meta::current_preprocessor_context()).size();
constexpr auto bad3 = preprocess(current_preprocessor_context(), {}, {}, tokenize("x")); // expected-error {{cannot pass a preprocessor context to 'preprocess': it takes macro definitions or 'std::meta::info{}'}}

// The null reflection: none, and its parts are none.
static_assert(macro_definitions_of(info{}) == info{});
static_assert(translation_unit_of(info{}) == info{});
static_assert(evaluation_place_of(info{}) == info{});
static_assert(preprocessor_definitions(std::meta::info{}).empty());
static_assert(preprocess({}, {}, {}, tokenize("__LINE__ __FILE__ __COUNTER__")) ==
              tokenize("__LINE__ __FILE__ __COUNTER__"));

// macro_definitions_of and preprocessor_definitions.
#define SQUARE(x) ((x) * (x))
#define NAME_OF(x) #x
#define FIELD(x) m_##x
constexpr auto here = std::meta::current_preprocessor_context();
constexpr auto defs = macro_definitions_of(here);
#undef SQUARE

consteval bool defines(std::meta::info d, std::string_view name) {
  for (auto [n, v] : preprocessor_definitions(d))
    if (n == name || n.starts_with(std::string(name) + "(")) return true;
  return false;
}
static_assert(defines(defs, "SQUARE"));              // taken before the #undef
static_assert(!defines(macro_definitions_of(std::meta::current_preprocessor_context()), "SQUARE"));

// A context used after the #undef keeps its meaning.
constexpr auto defs_late = macro_definitions_of(here);
static_assert(defines(defs_late, "SQUARE"));

consteval std::string_view replacement(info d, std::string_view head) {
  for (auto [n, v] : preprocessor_definitions(d))
    if (n == head) return v;
  return "<none>";
}
#define LOG(fmt, ...) log_sum(fmt, __VA_ARGS__)
#define GLOG(fmt, args...) f(fmt, args)
#define EMPTY()
#define TWO 2
#define NOTHING
constexpr auto defs2 = macro_definitions_of(current_preprocessor_context());
static_assert(replacement(defs, "SQUARE(x)") == "( ( x ) * ( x ) )");
static_assert(replacement(defs, "NAME_OF(x)") == "# x");
static_assert(replacement(defs, "FIELD(x)") == "m_ ## x");
static_assert(replacement(defs2, "LOG(fmt, ...)") == "log_sum ( fmt , __VA_ARGS__ )");
static_assert(replacement(defs2, "GLOG(fmt, args...)") == "f ( fmt , args )");
static_assert(replacement(defs2, "EMPTY()") == "");
static_assert(replacement(defs2, "TWO") == "2");
static_assert(replacement(defs2, "NOTHING") == "");
static_assert(defines(defs2, "__cplusplus"));         // predefined
static_assert(!defines(defs2, "__LINE__") && !defines(defs2, "__FILE__") &&
              !defines(defs2, "__COUNTER__") && !defines(defs2, "__DATE__") &&
              !defines(defs2, "__TIME__"));            // computed

// preprocess.
constexpr auto tu = translation_unit_of(here);
constexpr auto pl = evaluation_place_of(here);
constexpr auto a = preprocess(defs, tu, pl, tokenize("SQUARE(n + 1)"));
static_assert(a == tokenize("((n + 1) * (n + 1))"));
constexpr auto b = preprocess(defs, tu, pl, tokenize("NAME_OF(Widget)"));
static_assert(b == tokenize("\"Widget\""));
constexpr auto c = preprocess(defs, tu, pl, tokenize("FIELD(count)"));
static_assert(c == tokenize("m_count"));
constexpr auto d = preprocess(defs, tu, pl, tokenize("OTHER(1)"));
static_assert(d == tokenize("OTHER(1)"));
constexpr auto e = preprocess(defs, tu, pl, tokenize("SQUARE(1"));  // expected-error {{cannot preprocess the tokens: unterminated function-like macro invocation}}
constexpr auto f = preprocess({}, tu, pl, tokenize("SQUARE(2)"));
static_assert(f == tokenize("SQUARE(2)"));
static_assert(preprocess(defs_late, tu, pl, tokenize("SQUARE(SQUARE(3))")) ==
              tokenize("((((3) * (3))) * (((3) * (3))))"));
static_assert(preprocess(defs2, {}, {}, tokenize("LOG(\"%d\", 1, 2) EMPTY() TWO NOTHING")) ==
              tokenize("log_sum(\"%d\", 1, 2) 2"));
#define VA(...) [__VA_OPT__(x, ) __VA_ARGS__]
static_assert(preprocess(macro_definitions_of(current_preprocessor_context()), {}, {},
                         tokenize("VA() VA(1)")) == tokenize("[] [x, 1]"));
// The exception can be caught.
consteval bool unclosed_throws() {
  try { (void)preprocess(defs, {}, {}, tokenize("SQUARE(1")); }
  catch (std::meta::exception &) { return true; }
  return false;
}
static_assert(unclosed_throws());

// A macro forwarding to preprocess: # applies to the argument of the call.
@std::meta::macro
consteval seq name_of(seq, seq x) {
  auto user = std::meta::current_preprocessor_context();
  return preprocess(defs, translation_unit_of(user), evaluation_place_of(user),
                    tokenize("NAME_OF") + ^^{ (\(x)) });           // the string of the argument
}
static_assert(std::string_view(name_of!(Widget)) == "Widget");
@std::meta::macro
consteval seq name_of_literal(seq, seq x) { return ^^{ NAME_OF(\(x)) }; }
// NAME_OF is replaced where the literal is written: # makes a string of the
// interpolation as written, and no interpolation is done in a string.
static_assert(name_of_literal(^^{}, ^^{ Widget }) == tokenize(R"t("\(x)")t"));

// An interpolation passed to a preprocessor macro inside ^^{ }: the macro is
// replaced where the literal is written, the interpolation is done after.
#define TWICE(x) (x) + (x)
#define OUTER(x) TWICE(x) * 10
@std::meta::macro
consteval seq twice_literal(seq, seq x) { return ^^{ TWICE(\(x)) }; }
@std::meta::macro
consteval seq outer_literal(seq, seq x) { return ^^{ OUTER(\(x)) }; }
static_assert(twice_literal!(3) == 6);              // used twice
static_assert(outer_literal!(3) == 33);             // nested: (3) + (3) * 10
// ## in the literal pastes the token before the interpolation: an error.
consteval seq field_literal(seq, seq x) { return ^^{ FIELD(\(x)) }; } // expected-error {{pasting formed 'm_\', an invalid preprocessing token}}
// Through preprocess the interpolation is done first: ## pastes its tokens.
consteval seq field_pp(seq, seq x) {
  return preprocess(defs, {}, {}, tokenize("FIELD") + ^^{ (\(x)) });
}
static_assert(field_pp(^^{}, ^^{ count }) == tokenize("m_count"));

// Pragmas.
#define QUIET(x) _Pragma("clang diagnostic push") x _Pragma("clang diagnostic pop")
#define SAVE _Pragma("push_macro(\"N\")")
constexpr auto pp2 = std::meta::current_preprocessor_context();
constexpr auto q = preprocess(macro_definitions_of(pp2), translation_unit_of(pp2), evaluation_place_of(pp2),
                              tokenize("QUIET(int v;)"));
static_assert(q == tokenize("_Pragma(\"clang diagnostic push\") int v; _Pragma(\"clang diagnostic pop\")"));
consteval { queue_injection(q); }                                // the pragmas act here, around `int v;`
static_assert(sizeof(v) == sizeof(int));
constexpr auto r = preprocess(macro_definitions_of(pp2), translation_unit_of(pp2), evaluation_place_of(pp2), tokenize("SAVE"));
static_assert(r == tokenize("_Pragma(\"push_macro(\\\"N\\\")\")")); // only a token so far
consteval { queue_injection(r); }                                // expected-error {{cannot inject '#pragma push_macro', which changes macros}}
consteval { queue_injection(tokenize("_Pragma(\"pop_macro(\\\"N\\\")\")")); } // expected-error {{cannot inject '#pragma pop_macro', which changes macros}}
consteval { queue_injection(tokenize("_Pragma(\"GCC poison N2\")")); } // expected-error {{cannot inject '#pragma poison', which changes macros}}
int N2;                                                          // not poisoned

// A pragma in injected tokens acts where they are injected.
[[deprecated]] int old_f();
#define SILENT(x) _Pragma("clang diagnostic push") _Pragma("clang diagnostic ignored \"-Wdeprecated-declarations\"") x _Pragma("clang diagnostic pop")
constexpr auto silent = preprocess(macro_definitions_of(current_preprocessor_context()), {}, {},
                                   tokenize("SILENT(int quiet_v = old_f();)"));
consteval { queue_injection(silent); }                           // no warning
consteval { queue_injection(tokenize("int loud_v = old_f();")); } // expected-warning {{'old_f' is deprecated}}

// gtl::import_macro in the same translation unit.
consteval { queue_injection(gtl::import_macro(defs2, "LOG", "log")); }
consteval { queue_injection(gtl::import_macro(defs2, "TWO", "two")); }
consteval { queue_injection(gtl::import_macro(defs2, "NO_SUCH", "nope")); } // expected-error {{cannot import macro 'NO_SUCH': the macro definitions have no such macro}}
constexpr int log_sum(const char *, int a, int b) { return a + b; }
static_assert(log!("%d %d", 1, 2) == 3);
static_assert(two!() == 2);
static_assert(two!(+ 1) == 3);                       // object-like: the arguments as they are

// In a template, the point of instantiation.
template <int N> struct TT { static constexpr auto c = current_preprocessor_context(); };
#define LATE 1
static_assert(defines(macro_definitions_of(TT<1>::c), "LATE"));

// The computed macros.
#line 100 "main.cpp"
#define STR(x) STR_(x)
#define STR_(x) #x
#define WHERE __FILE__ ":" STR(__LINE__)
#define UNIQUE(p) UNIQUE_(p, __COUNTER__)
#define UNIQUE_(p, n) UNIQUE__(p, n)
#define UNIQUE__(p, n) p##n
#line 7 "lib.h"
constexpr auto lib = std::meta::current_preprocessor_context();  // line 7 of lib.h
#line 110 "main.cpp"

@std::meta::macro
consteval seq where(seq, seq) {
  auto user = std::meta::current_preprocessor_context();             // the call of where!
  return preprocess(macro_definitions_of(lib), translation_unit_of(user), evaluation_place_of(user), tokenize("WHERE"));
}
@std::meta::macro
consteval seq unique(seq, seq p) {
  auto user = std::meta::current_preprocessor_context();
  return preprocess(macro_definitions_of(lib), translation_unit_of(user), evaluation_place_of(user),
                    tokenize("UNIQUE") + ^^{ (\(p)) });
}

#line 20 "main.cpp"
constexpr std::string_view w = where!();
static_assert(w == "main.cpp:20");
constexpr int base = __COUNTER__;
namespace uq {
int UNIQUE(v);
int unique!(v);                     // the same counter
int UNIQUE(v);
}
static_assert(__COUNTER__ == base + 4);
static_assert(identifier_of(members_of(^^uq, access_context::unchecked())[1]) == "v" + itos(base + 2));
constexpr auto x = preprocess(macro_definitions_of(lib), translation_unit_of(lib), evaluation_place_of(lib), tokenize("WHERE"));
static_assert(x == tokenize("\"lib.h\" \":\" \"7\""));                // the place of lib
// Without a place __LINE__ and __FILE__ stay; without a translation unit __COUNTER__ stays.
static_assert(preprocess(macro_definitions_of(lib), {}, {}, tokenize("WHERE __COUNTER__")) ==
              tokenize("__FILE__ \":\" \"__LINE__\" __COUNTER__"));
