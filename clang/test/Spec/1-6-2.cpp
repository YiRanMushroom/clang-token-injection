// recon/spec/behavior.md 1.6, example 2: token reflections: constructor initializers.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;
using seq = token_sequence;

int compute(int x, int y = 10) { int r = x * y; return r + 1; }   // from the example before
void run();
struct Base { Base(int); };
struct W : Base {
  int a; int b;
  W(int x) : Base(x), a(x + 1), b{2} { run(); }
};
consteval info w_ctor() {
  for (info m : members_of(^^W, access_context::unchecked()))
    if (is_constructor(m) && !is_special_member_function(m))
      return m;
  throw 0;
}
constexpr info ctor = w_ctor();   /* the reflection of W::W(int) */
constexpr info body = function_body_of(ctor);
consteval {
  auto inits = member_initializers_of(body);    // a std::vector: one entry per initializer after the colon, in order
  if (inits.size() != 3) throw 1;                                                // inits.size() == 3
  if (inits[0].first != ^^Base || inits[0].second != ^^{ (x) }) throw 2;         // Base(x)
  if (inits[1].first != ^^W::a || inits[1].second != ^^{ (x + 1) }) throw 3;     // a(x + 1)
  if (inits[2].first != ^^W::b || inits[2].second != ^^{ {2} }) throw 4;         // b{2}: the brackets are included
}
static_assert(body_tokens_of(body) == ^^{ { run(); } });                       // the braces part only
static_assert(member_initializers_of(function_body_of(^^compute)).empty());    // OK: not a constructor
