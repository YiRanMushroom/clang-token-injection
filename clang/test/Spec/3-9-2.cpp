// recon/spec/behavior.md 3.9, example 2: a reflection of the wrong kind is an error (exception).

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

// expected-note@*:* {{uncaught exception of type 'std::meta::exception': 'macro_definitions_of: expected a preprocessor context}}
constexpr auto bad1 = std::meta::macro_definitions_of(^^int);                    // expected-error {{constexpr variable 'bad1' must be initialized by a constant expression}}
// expected-note@*:* {{uncaught exception of type 'std::meta::exception': 'preprocessor_definitions: expected macro definitions}}
constexpr auto bad2 = std::meta::preprocessor_definitions(                       // expected-error {{constexpr variable 'bad2' must be initialized by a constant expression}}
                        std::meta::current_preprocessor_context());             // error (exception): a context,
                                                                                 // not its macro definitions
