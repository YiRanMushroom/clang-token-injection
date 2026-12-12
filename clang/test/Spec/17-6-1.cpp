// recon/spec/behavior.md 17.6, example 1: the primitives of std::meta::raw in
// <meta>, each called as the synopsis declares it.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

#include <meta>
#include <concepts>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace raw = std::meta::raw;
static_assert(std::same_as<raw::address, std::uint64_t>);

struct S { int a; double b; std::meta::info r; };

consteval bool primitives() {
  std::size_t bytes = 64;
  std::same_as<raw::address> auto p = raw::alloc(bytes);
  raw::store<int>(p, 7);
  std::same_as<int> auto i = raw::load<int>(p);
  raw::store(p + 8, S{1, 2.5, ^^S});
  S s = raw::load<S>(p + 8);
  bool ok = i == 7 && s.a == 1 && s.b == 2.5 && s.r == ^^S;

  raw::address q = raw::alloc(bytes);
  raw::set(q, static_cast<unsigned char>('x'), bytes);
  raw::copy_from(q, std::string_view("hello"));
  raw::copy(q + 2, q, 5);                                   // may overlap: "hehello"
  std::same_as<int> auto c1 = raw::compare(q, q + 2, 2);
  std::same_as<int> auto c2 = raw::compare(q, std::string_view("hehello"));
  std::same_as<std::size_t> auto f1 = raw::find(q, bytes, static_cast<unsigned char>('o'));
  std::same_as<std::size_t> auto f2 = raw::find(q, 7, static_cast<unsigned char>('z'));   // bytes when not found
  std::same_as<std::string_view> auto v = raw::view(q, 7);
  ok = ok && c1 == 0 && c2 == 0 && f1 == 6 && f2 == 7;

  std::same_as<std::size_t> auto n = raw::gather(q, 8, ^^S, raw::list::nonstatic_data_members);
  ok = ok && n == 3 && raw::load<std::meta::info>(q) == ^^S::a;
  n = raw::gather(q, 1, ^^S, raw::list::nonstatic_data_members);  // too little capacity: the count needed
  ok = ok && n == 3;

  const int from[3] = {1, 2, 3};
  int to[3] = {};
  raw::store_range(q, from, 3);
  raw::load_range(to, q, 3);
  ok = ok && to[0] == 1 && to[2] == 3;

  raw::free(q);
  raw::free(p);

  // relocate: the objects move bit for bit, and every pointer into them
  // follows, also one from inside (a short string's pointer to its buffer)
  // and the caller's own; a pointer one past the storage does not.
  std::allocator<std::string> a;
  std::string *src = a.allocate(2), *dst = a.allocate(2), *one = a.allocate(1);
  std::string *src_end = src + 2, *dst_end = dst + 2;
  std::construct_at(src, "a short one");
  std::construct_at(src + 1, "a string longer than the small buffer of any library");
  raw::relocate_range(dst, src, 2);
  ok = ok && src == dst_end - 2 && dst[0] == "a short one" && dst[1].size() > 30;
  raw::relocate(one, dst);
  ok = ok && dst == one && *one == "a short one" && dst_end[-1].size() > 30;
  std::destroy_at(one);
  std::destroy_at(dst_end - 1);
  a.deallocate(src_end - 2, 2);
  a.deallocate(dst_end - 2, 2);
  a.deallocate(one, 1);
  return ok && v == "hehello";
}
static_assert(primitives());
