// recon/spec/behavior.md 11.4, example 2: a token decorator in the replacing tokens runs on the replacing declaration.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <type_traits>
using namespace std::meta;
using seq = token_sequence;

// strip_final (13.2): works on tokens; takes `final` out. Here it must get `struct Z final { };`.
consteval decorator_result strip_final(seq decl) {
  if (decl != ^^{ struct Z final { }; })
    throw 1;
  seq out;
  for (std::size_t i = 0; i < decl.size(); ++i)
    if (decl.subseq(i, 1) != ^^{ final })
      out = out + decl.subseq(i, 1);
  return replace(out);
}

consteval decorator_result late2(info c) {
  return replace(^^{ @strip_final struct Z final { }; });      // OK: strip_final gets `struct Z final { };`
}

@late2 struct Z { int old; };
static_assert(is_class_type(^^Z) && is_complete_type(^^Z));
static_assert(!std::is_final_v<Z>);          // strip_final ran on the replacing declaration, before it was parsed
template <class T> constexpr bool has_old = requires { &T::old; };
static_assert(!has_old<Z>);                 // late2 replaced the written Z
