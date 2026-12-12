// recon/spec/behavior.md 17.1, example 2: gtl matches punctuators by their characters; several tokens match only when joint.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <gtl/tokens>
using namespace std::meta;

static_assert(gtl::find_top_level(^^{ x >> y }, ">") == 1);      // the first half of >>
static_assert(gtl::find_top_level(^^{ x >>= y }, ">>") == 1);
static_assert(gtl::find_top_level(^^{ x > > y }, ">>") == 4);    // not joint: not found (size 4)
static_assert(gtl::find_top_level(^^{ a => b }, "=>") == 1);     // = and > are two tokens, joint
static_assert(gtl::find_top_level(^^{ a = > b }, "=>") == 4);    // not joint: not found (size 4)

static_assert(^^{ x > > y }.size() == 4 && ^^{ a = > b }.size() == 4);
static_assert(^^{ a => b }.size() == 4);                         // = and > are two tokens
