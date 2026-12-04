// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify %s -fexperimental-new-constant-interpreter

// __builtin_meta_hash (an extension; the spec is shared with the GCC fork):
// FNV-1a 64 (offset basis 0xcbf29ce484222325, prime 0x100000001b3) over the
// Itanium mangling of the reflection as a template argument, from "Dm" on.
// The expected values hash the strings in the comments (the reflection
// argument of the mangling of f<R> below, without its leading L).

#include <meta>

using size_t = decltype(sizeof(0));

namespace ns {
struct S {
  int mem;
};
void fn(int);
} // namespace ns

template <std::meta::info R> void f() {}

static_assert(__has_builtin(__builtin_meta_hash));
static_assert(__is_same(decltype(__builtin_meta_hash(^^int)), size_t));

// _Z1fILDmtyiEEvv
static_assert(__builtin_meta_hash(^^int) == 0x6602e6ff9fab351fULL);
// _Z1fILDmns2nsEEvv
static_assert(__builtin_meta_hash(^^ns) == 0xea3cdb885dc94b51ULL);
// _Z1fILDmdm2ns1S3memEEvv
static_assert(__builtin_meta_hash(^^ns::S::mem) == 0xacd69cd6b9aa52bfULL);
// _Z1fILDmfnN2ns2fnEiEEvv
static_assert(__builtin_meta_hash(^^ns::fn) == 0x24461edafe04ad76ULL);
// _Z1fILDmvlLi42EEEvv
static_assert(__builtin_meta_hash(std::meta::reflect_constant(42)) ==
              0x9b814aa047681eb3ULL);
// The null reflection.
static_assert(__builtin_meta_hash(std::meta::info{}) == 0);

// Equal reflections hash equally; these differ.
constexpr std::meta::info I = ^^int;
static_assert(__builtin_meta_hash(I) == __builtin_meta_hash(^^int));
static_assert(__builtin_meta_hash(std::meta::reflect_constant(42)) ==
              __builtin_meta_hash(std::meta::reflect_constant(42)));
static_assert(__builtin_meta_hash(^^int) != __builtin_meta_hash(^^long));
static_assert(__builtin_meta_hash(std::meta::reflect_constant(42)) !=
              __builtin_meta_hash(std::meta::reflect_constant(42L)));

consteval size_t hashOf(std::meta::info R) { return __builtin_meta_hash(R); }
static_assert(hashOf(^^ns::fn) == __builtin_meta_hash(^^ns::fn));

// Consteval only.
void runtime() {
  std::meta::info r = ^^int; // expected-error {{consteval-only value}}
  (void)__builtin_meta_hash(r); // expected-error {{cannot take address of consteval function '__builtin_meta_hash' outside of an immediate invocation}}
}
