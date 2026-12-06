// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -std=c++26 -freflection -fsyntax-only -verify %s \
// RUN:   -fexperimental-new-constant-interpreter

// P4101: the representation of a reflection is not observable in a constant
// expression; bit_cast from or to std::meta::info (or a class containing one)
// is not a constant expression (GCC: the same).

using info = decltype(^^int);
struct S { info m; }; // #m
struct L { unsigned long v; };

constexpr auto b1 = __builtin_bit_cast(unsigned long, ^^int); // expected-error {{constexpr variable 'b1' must be initialized by a constant expression}} expected-note {{bit_cast from a std::meta::info type is not allowed in a constant expression}}
constexpr auto b2 = __builtin_bit_cast(L, S{^^int});          // expected-error {{constexpr variable 'b2' must be initialized by a constant expression}} expected-note {{bit_cast from a std::meta::info type is not allowed in a constant expression}}
// expected-note@#m {{invalid type 'info' (aka 'std::meta::info') is a member of 'S'}}
constexpr auto b3 = __builtin_bit_cast(info, 0ul);            // expected-error {{constexpr variable 'b3' must be initialized by a constant expression}}
