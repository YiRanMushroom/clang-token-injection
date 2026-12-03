// Converted from gcc/testsuite/g++.dg/token-injection/inject-property-nontemplate.C by dg2lit.py
// XFAIL: *
// clang: needs entity tokens that designate their entity where injected tokens are parsed (T1-ENTITY).
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection %s -o %t
// RUN: %t
// P4380R1 §2 — the property example: member, getter and setter queued separately (example from P3294R2 §4.7)

#include <meta>
#include <string>
#include <string_view>
#include <type_traits>

consteval auto property(std::meta::info type, std::string_view name) -> void {
  auto member = std::meta::id("m_", name);

  queue_injection(^^{ \(type) \(member); });

  queue_injection(^^{
    auto \(std::meta::id("get_", name))() -> \(type) const& {
      return \(member);
    }
  });

  queue_injection(^^{
    auto \(std::meta::id("set_", name))(\(type) const& x) -> void {
      \(member) = x;
    }
  });
}

struct Book {
  consteval {
    property(^^std::string, "title");
    property(^^std::string, "author");
  }
};

static_assert(std::is_same_v<decltype(Book::m_title), std::string>);
static_assert(std::is_same_v<decltype(&Book::get_author), std::string const& (Book::*)()>);
static_assert(std::is_same_v<decltype(&Book::set_title), void (Book::*)(std::string const&)>);
static_assert(nonstatic_data_members_of(^^Book, std::meta::access_context::unchecked()).size() == 2);

int main() {
  Book b;
  b.set_title("Elements");
  b.set_author("Euclid");
  if (b.get_title() != "Elements") __builtin_abort();
  if (b.get_author() != "Euclid") __builtin_abort();
  if (b.m_author != "Euclid") __builtin_abort();
}
