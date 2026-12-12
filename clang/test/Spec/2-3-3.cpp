// recon/spec/behavior.md 2.3, example 3: current_access() and access_specifier(kind).

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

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

class K2 {
public:
  consteval {
    auto saved = current_access();                   // access_kind::public_
    if (saved != access_kind::public_) throw 1;
    queue_injection(^^{ private: int hidden; \(access_specifier(saved)) });
  }                                                  // injected:  private: int hidden; public:
  int shown;                                         // public, as written
};

consteval { auto a = current_access(); }             // expected-error {{}}

static_assert(is_private(member(^^K2, "hidden")));
static_assert(is_public(member(^^K2, "shown")));
static_assert(access_specifier(access_kind::public_) == ^^{ public: });
static_assert(access_specifier(access_kind::protected_) == ^^{ protected: });
static_assert(access_specifier(access_kind::private_) == ^^{ private: });
