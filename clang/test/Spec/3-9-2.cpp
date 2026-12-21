// recon/spec/behavior.md 3.9, example 2: a reflection of the wrong kind is an error (exception).

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

constexpr auto bad1 = std::meta::macro_definitions_of(^^int);                    // expected-error {{cannot pass a type to 'macro_definitions_of': it takes a preprocessor context or 'std::meta::info{}'}}
constexpr auto bad2 = std::meta::preprocessor_definitions(                       // expected-error {{cannot pass a preprocessor context to 'preprocessor_definitions': it takes macro definitions or 'std::meta::info{}'}}
                        std::meta::current_preprocessor_context());             // error (exception): a context,
                                                                                 // not its macro definitions
