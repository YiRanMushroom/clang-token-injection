// recon/spec/behavior.md 10.3, example 1: add_base adds a base class while the class is open;
// define_base gives the details of the base; a complete class takes no base.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
#include <type_traits>
using namespace std::meta;

struct Base { };

consteval decorator_result base(info c) {
  add_base(c, ^^Base);                       // as if `: Base` (or `, Base`) had been written
  return keep();
}
@base struct D { };

// The same written out, to compare with.
struct Written : Base { };
consteval info only_base(info c) {
  auto b = bases_of(c, access_context::unchecked());
  if (b.size() != 1)
    throw 1;
  return b[0];
}
static_assert(std::is_base_of_v<Base, D>);
static_assert(type_of(only_base(^^D)) == ^^Base);
static_assert(is_public(only_base(^^D)) == is_public(only_base(^^Written)));
static_assert(is_virtual(only_base(^^D)) == is_virtual(only_base(^^Written)));

consteval decorator_result vbase(info c) {
  add_base(c, define_base(^^Base, {.is_virtual = true}));   // define_base gives the details of the base
  return keep();
}
// The example does not apply vbase.
@vbase struct VD { };
static_assert(type_of(only_base(^^VD)) == (^^Base) && is_virtual(only_base(^^VD)));

struct Done { };
consteval { add_base(^^Done, ^^Base); }      // expected-error {{could not evaluate consteval block}}
// expected-note@*:* {{cannot add a base to 'Done': class is already complete}}
static_assert(!std::is_base_of_v<Base, Done>);
