// Converted from gcc/testsuite/g++.dg/token-injection/exit-poem.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// P4380R1 §2 — M2 exit: the `poem` example, indexing, subseq, size and equality exactly as the paper has them

#include <concepts>
#include <meta>

// Not valid C++, but a valid token sequence: the contents are only lexed.
constexpr auto poem = ^^{
    if volatile or bitor
    try short break
    goto this private void, float
    and return new
};

static_assert(poem[0] == ^^{ if });
static_assert(poem.subseq(0, 1) == ^^{ if });
static_assert(poem.size() == 16); // 15 keywords and a comma

// The same facts through the rest of the M2 API.
static_assert(std::same_as<decltype(poem), const std::meta::token_sequence>);
static_assert(poem.back() == ^^{ new });
static_assert(poem[11] == ^^{ , });
static_assert(token_kind_of(poem[11]) == std::meta::token_kind::punctuator);
static_assert(poem.subseq(4, 3) == ^^{ try short break });
static_assert(poem.subseq(0, 4) + poem.subseq(4) == poem);

// "\(poem.size()) would be the value 16 (note: not an integer literal)".
static_assert((^^{ \(std::meta::reflect_constant(poem.size())) }).size() == 1);
