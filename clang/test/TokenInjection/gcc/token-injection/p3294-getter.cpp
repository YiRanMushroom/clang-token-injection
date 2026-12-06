// Converted from gcc/testsuite/g++.dg/token-injection/p3294-getter.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// The P3294R2 getter example in the spec's spellings: \(std::meta::id(...)),
// \(e), and \(e) with a reflection used inside a splice.

#include <meta>
#include <string_view>
using namespace std::literals;

consteval std::meta::token_sequence make_getter (std::string_view name, std::meta::info type)
{
  return ^^{
    auto \(std::meta::id("get_"sv, name))() const -> [:\(type):] const& {
      return \(std::meta::id("m_"sv, name));
    }
  };
}

consteval std::meta::token_sequence twice (std::meta::token_sequence a)
{
  return ^^{ \(a) \(a) };
}

static_assert (make_getter ("x", ^^int)
	       == ^^{ auto get_x() const -> [:\(^^int):] const& { return m_x; } });
static_assert (twice (^^{ a , }) == ^^{ a , a , });
// \(std::meta::id(...)) is \(std::meta::id (...)).
static_assert (^^{ \(std::meta::id("get_"sv, 1)) } == ^^{ \(std::meta::id ("get_", 1)) });

consteval {
  __report_tokens (twice (make_getter ("x", ^^int))); // expected-note {{auto get_x() const -> [:^^int:] const& { return m_x; } auto get_x}}
}
