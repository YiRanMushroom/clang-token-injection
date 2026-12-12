// recon/spec/behavior.md 1.5, example 2: is_joint: a token directly followed by the next token of its sequence.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// expected-no-diagnostics
#include <meta>
using namespace std::meta;
using seq = token_sequence;

static_assert(^^{ a >> b }.size() == 3 && ^^{ a > > b }.size() == 4);
static_assert(is_joint(^^{ x>y }[0]) && !is_joint(^^{ x > y }[0]));
static_assert(!is_joint((^^{ > } + ^^{ > })[0]));

static_assert(^^{ a >> b } != ^^{ a > > b });
static_assert(is_joint(tokenize("x>y")[0]) && !is_joint(tokenize("x > y")[0]));
