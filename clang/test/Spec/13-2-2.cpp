// recon/spec/behavior.md 13.2, example 2: then() from a token decorator: a token decorator runs at once, an info decorator after parsing.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <type_traits>
using namespace std::meta;
using seq = token_sequence;

consteval decorator_result strip_final(seq decl);      // works on tokens
consteval decorator_result add_id(info c) { return add_members(^^{ int id = 0; }); }

// The definition the example leaves out: takes `final` out. It must run before the declaration is parsed and
// before add_id: on exactly the tokens that were written.
consteval decorator_result strip_final(seq decl) {
  if (decl != ^^{ struct Player final { }; })
    throw 1;
  seq out;
  for (std::size_t i = 0; i < decl.size(); ++i)
    if (decl.subseq(i, 1) != ^^{ final })
      out = out + decl.subseq(i, 1);
  return replace(out);
}

consteval decorator_result entity(seq decl) {
  return then(^^strip_final)         // now, still before parsing
        .with_next(then(^^add_id));  // later, on the parsed class
}
@entity struct Player final { };

static_assert(!std::is_final_v<Player>);
static_assert(std::is_same_v<decltype(Player::id), int> && Player{}.id == 0);
static_assert(nonstatic_data_members_of(^^Player, access_context::unchecked()).size() == 1);
