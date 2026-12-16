// The char_traits fast path (PERF-WIRE-BULK-BYTES) takes one step per call,
// not one per character: with a step limit far below the characters walked,
// the loops still evaluate. Through std::char_traits<char> (libstdc++
// forwards it to __gnu_cxx::char_traits in constant evaluation) and through
// a character type whose std::char_traits members are libstdc++'s
// __gnu_cxx::char_traits ones. Once the call to the fast path was lost in a
// merge and every character took its steps again, and a string literal,
// which the interpreter reads from the literal itself (a string pointer), was
// never taken (FIX-CHAR-TRAITS-FASTPATH). libc++ passes too (checked by hand
// with the headers of an upstream build).

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -fsyntax-only -Xclang -verify %s \
// RUN:   -fconstexpr-steps=20000

// expected-no-diagnostics
#include <string>

constexpr const char *Name = "member_with_a_longish_name_0000_and_more_text_0123456789";

consteval unsigned long lengths() {
  unsigned long n = 0;
  for (int i = 0; i != 1000; ++i)
    n += std::char_traits<char>::length(Name);
  return n;
}
static_assert(lengths() == 1000 * 56);

consteval int compares() {
  std::string a(500, 'x'), b(500, 'x');
  int n = 0;
  for (int i = 0; i != 100; ++i)
    n += std::char_traits<char>::compare(a.data(), b.data(), a.size()) == 0;
  return n;
}
static_assert(compares() == 100);

// The storage a string allocates holds characters whose lifetime has not
// begun; libstdc++ fills and copies it by std::construct_at, and so does the
// fast path (PERF-WIRE-STRING-RETURN: a 2 MB string took seconds).
consteval unsigned long fills() {
  std::string a(15000, 'x');
  std::string b = a;
  return a.size() + b.size() + (b[14999] == 'x');
}
static_assert(fills() == 30001);

// libstdc++ only: libc++ has no std::char_traits<unsigned char>.
#ifdef __GLIBCXX__
consteval unsigned long unsigned_lengths() {
  unsigned char s[600] = {};
  for (int i = 0; i != 599; ++i)
    s[i] = 'a';
  unsigned long n = 0;
  for (int i = 0; i != 30; ++i)
    n += std::char_traits<unsigned char>::length(s);
  return n;
}
static_assert(unsigned_lengths() == 30 * 599);
#endif
