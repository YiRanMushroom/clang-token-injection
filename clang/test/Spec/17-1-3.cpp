// recon/spec/behavior.md 17.1, example 3: gtl::spelling_of gives the spelling of one token as written.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <gtl/tokens>
using namespace std::meta;

static_assert(gtl::spelling_of(^^{ 3.5 }[0]) == "3.5");
static_assert(gtl::spelling_of(^^{ 0x10 }[0]) == "0x10");
static_assert(gtl::spelling_of(^^{ "a\n" }[0]) == R"("a\n")");          // as written: backslash and n

static_assert(gtl::spelling_of(^^{ "a\n" }[0]).size() == 5);          // " a \ n "
