// Converted from gcc/testsuite/g++.dg/token-injection/p4380-getter.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// P4380R1: the getter example with the single interpolator \(e) and
// std::meta::id, built by a consteval function from its parameters.

#include <meta>
#include <string_view>
using namespace std::meta;

consteval token_sequence make_getter (std::string_view name, info type)
{
  return ^^{
    auto \(id("get_", name))() const -> \(type) const& {
      return \(id("m_", name));
    }
  };
}

// \(type) is one token standing for the type, not the keyword int.
static_assert (make_getter ("x", ^^int)
	       == ^^{ auto get_x() const -> \(^^int) const& { return m_x; } });
static_assert (make_getter ("x", ^^int)
	       != ^^{ auto get_x() const -> int const& { return m_x; } });
static_assert (make_getter ("x", ^^int) != make_getter ("y", ^^int));
static_assert (make_getter ("x", ^^int) != make_getter ("x", ^^long));

consteval token_sequence both (token_sequence a, token_sequence b, int n)
{
  // A token sequence is inserted in place; an integer is one token.
  return ^^{ \(a) \(b) int \(id("n", n)) = \(std::meta::reflect_constant(n * 2)); };
}
static_assert (both (make_getter ("x", ^^int), ^^{ ; }, 3)
	       == ^^{ auto get_x() const -> \(^^int) const& { return m_x; } ;
		      int n3 = \(std::meta::reflect_constant(6)); });

consteval {
  __report_tokens (make_getter ("x", ^^int)); // expected-note-re {{token sequence: auto get_x() const -> ^^int const& {{[{]}} return m_x; {{[}]}}}}
  __report_tokens (both (^^{ a }, ^^{ b }, 4)); // expected-note {{token sequence: a b int n4 = std::meta::reflect_constant(8);}}
}
