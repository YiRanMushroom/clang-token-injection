// B5 (both modes): an erroneous macro call where a type is read stands as
// 'int', so the declaration stays what it was written as and nothing more is
// reported (before: "variable has incomplete type 'void'", the parameter
// list read as an initializer).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
#include <meta>
using seq = std::meta::token_sequence;
consteval seq id_impl(seq, seq a) { return ^^{ (\(a)) }; }
consteval pick!(int) = id_impl;
template <class T> void p(pick!(T) x);   // expected-error {{no macro 'pick!' accepts the arguments}}
void q(pick!("s") y);                    // expected-error {{no macro 'pick!' accepts the arguments}}
// expected-note@* 0+ {{candidate function not viable}}
