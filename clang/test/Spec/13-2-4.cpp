// recon/spec/behavior.md 13.2, example 4: an info decorator brings in a token decorator, which gets the tokens of the declaration as it is now.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <type_traits>
using namespace std::meta;
using seq = token_sequence;

// strip_final of the example before: works on tokens, takes `final` out.
consteval decorator_result strip_final(seq decl) {
  if (decl != ^^{ struct Player final { }; })
    throw 1;
  seq out;
  for (std::size_t i = 0; i < decl.size(); ++i)
    if (decl.subseq(i, 1) != ^^{ final })
      out = out + decl.subseq(i, 1);
  return replace(out);
}

consteval decorator_result late(info c) {
  return then(^^strip_final);        // OK: strip_final runs next, on the tokens of the declaration;
}                                    //   its replace(...) replaces the entity as in chapter 11
@late struct Player final { };

static_assert(is_complete_type(^^Player) && !std::is_final_v<Player>);

consteval decorator_result am(info) { return add_members(^^{ static constexpr int added = 1; }); }
consteval decorator_result see(seq d);          // d = `struct Q2 { static constexpr int added = 1; };`
// The definition the example leaves out: checks d, and declares  see_ran  after the entity.
consteval decorator_result see(seq d) {
  if (d != ^^{ struct Q2 { static constexpr int added = 1; }; })
    throw 2;
  return define_outside(^^{ constexpr bool see_ran = true; });
}
consteval decorator_result late2(info) { return then(^^see); }
@am @late2 struct Q2 { };

static_assert(see_ran);
static_assert(Q2::added == 1);
