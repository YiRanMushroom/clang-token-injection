// Converted from gcc/testsuite/g++.dg/decorators/qualified-metafn.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fdecorators -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// X2 decorators — the expression after @ may be a qualified name; ordinary lookup from the point of the declaration, no ADL

#include <meta>
#include <type_traits>

namespace lib {
  consteval auto one_int(std::meta::info) -> std::meta::decorator_result {
    return std::meta::add_members(^^{ int v; });
  }
  namespace detail {
    consteval auto one_int2(std::meta::info) -> std::meta::decorator_result {
      return std::meta::add_members(^^{ int w; });
    }
  }
  struct Tools {
    static consteval auto member_fn(std::meta::info) -> std::meta::decorator_result {
      return std::meta::add_members(^^{ int v; });
    }
  };
}

@lib::one_int struct A { };
@::lib::detail::one_int2 class B { };
@lib::Tools::member_fn struct C { };

namespace user {
  using lib::one_int;
  @one_int struct D { };
}

static_assert(std::is_class_v<A> and std::is_class_v<B> and std::is_class_v<C> and std::is_class_v<user::D>);
static_assert(std::is_aggregate_v<A> and not std::is_aggregate_v<B>);   // B: `class`, w is private

// In a chain each name is looked up separately.
@lib::one_int @lib::detail::one_int2 struct Chain { };
static_assert(sizeof(Chain) == 2 * sizeof(int));

// Whitespace and newlines after @ are immaterial.
@ lib::one_int struct E { };
@
  lib::one_int
  struct F { };
static_assert(sizeof(E) == sizeof(F));

// No ADL: there is no argument written at the call.
// clang: Clang's wording for the undeclared name.
@one_int struct G { };          // expected-error {{undeclared identifier 'one_int'}}
