// recon/spec/behavior.md 2.3, example 2: access is the access in effect where the block stands.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// expected-no-diagnostics
#include <string_view>
#include <meta>
using namespace std::meta;
using seq = token_sequence;

consteval info member(info cls, std::string_view name) {
  for (info m : members_of(cls, access_context::unchecked()))
    if (has_identifier(m) && identifier_of(m) == name)
      return m;
  throw 0;
}

class K {
  consteval { queue_injection(^^{ int a; }); }                  // a is private (class default)
public:
  consteval { queue_injection(^^{ int b; }); }                  // b is public
  consteval { queue_injection(^^{ private: int c; }); }         // c is private
  int after;                                                    // after is private too: the `private:` from the
};                                                              //   injected tokens stays in effect. The user's
                                                                //   responsibility.

static_assert(is_private(member(^^K, "a")));
static_assert(is_public(member(^^K, "b")));
static_assert(is_private(member(^^K, "c")));
static_assert(is_private(member(^^K, "after")));
