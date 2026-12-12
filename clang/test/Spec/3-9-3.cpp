// recon/spec/behavior.md 3.9, example 3: macro_definitions_of(context): everything #defined and not #undefined before the point.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <type_traits>
using seq = std::meta::token_sequence;
using namespace std::meta;

#define SQUARE(x) ((x) * (x))
#define NAME_OF(x) #x
#define FIELD(x) m_##x
constexpr auto here = std::meta::current_preprocessor_context();
constexpr auto defs = macro_definitions_of(here);
#undef SQUARE

// Added: the context and its part are reflections (the example states no
// outcome; example 4 uses these definitions).
static_assert(std::is_same_v<decltype(here), const info> && std::is_same_v<decltype(defs), const info>);
static_assert(here != info{} && defs != info{} && defs != here);
