// RUN: %clang_cc1 -std=c++26 -freflection -fexperimental-new-constant-interpreter -fsyntax-only \
// RUN:   -Wno-unused-value -verify %s
//
// Ported from GCC g++.dg/reflect/value8.C (P4101 consteval-only values): the
// dg- directives are replaced by -verify expectations of Clang's diagnostics,
// which are on the lines of GCC's.

// PR c++/125820
// P4101R1, Consteval-only Values for C++26



using info = decltype(^^int);

void
uneval ()
{
  auto a = sizeof(^^int);
  auto b = alignof (decltype (^^int));
  auto c = noexcept (^^int == ^^void);
  auto d = sizeof (info);
  auto e = requires { ^^int; };
  __extension__ using U = decltype (({ ^^int; }));
}

void
discarded ()
{
  (void) ^^int; // expected-error {{consteval-only value outside an immediate function context}}
  static_cast<void> (^^int); // expected-error {{consteval-only value outside an immediate function context}}
  ^^int; // expected-error {{consteval-only value outside an immediate function context}}
  ^^int, 42; // expected-error {{consteval-only value outside an immediate function context}}
  auto b1 = (^^int, 42); // expected-error {{'b1' is initialized with a consteval-only value but is not declared constexpr}}
  auto b2 = (42, ^^int); // expected-error {{'b2' is initialized with a consteval-only value but is not declared constexpr}}
  __extension__ auto b3 = ({ (^^int, 42); }); // expected-error {{'b3' is initialized with a consteval-only value but is not declared constexpr}}
  __extension__ auto b4 = ({ (42, ^^int); }); // expected-error {{'b4' is initialized with a consteval-only value but is not declared constexpr}}
  auto b5 = (^^int == ^^void, 42); // expected-error {{'b5' is initialized with a consteval-only value but is not declared constexpr}}
}

void
stmt_exprs (bool cond)
{
  __extension__ auto c1 = ({ ^^int; 42; }); // expected-error {{'c1' is initialized with a consteval-only value but is not declared constexpr}}
  __extension__ auto c2 = ({ 42; ^^int; }); // expected-error {{'c2' is initialized with a consteval-only value but is not declared constexpr}}
  __extension__ auto c3 = ({ ({ ^^int; }); }); // expected-error {{'c3' is initialized with a consteval-only value but is not declared constexpr}}
  __extension__ auto c4 = ({ ({ ^^int; }); 42; }); // expected-error {{'c4' is initialized with a consteval-only value but is not declared constexpr}}
  __extension__ auto c5 = ({ if (cond) ; ^^int; }); // expected-warning {{if statement has empty body}} // expected-note {{put the semicolon on a separate line to silence this warning}} // expected-error {{'c5' is initialized with a consteval-only value but is not declared constexpr}}
  __extension__ auto c6 = ({ if (cond) (void) ^^int; 42; }); // expected-error {{'c6' is initialized with a consteval-only value but is not declared constexpr}}
  __extension__ auto c7 = ({ while (0) { ^^int; } 42; }); // expected-error {{consteval-only value outside an immediate function context}} // expected-error {{'c7' is initialized with a consteval-only value but is not declared constexpr}}
  __extension__ auto c8 = ({ for (int i = 0; i < 2; ++i) { ^^int; } 42; }); // expected-error {{consteval-only value outside an immediate function context}} // expected-error {{'c8' is initialized with a consteval-only value but is not declared constexpr}}
  __extension__ auto c9 = ({ switch (cond) { case 0: ^^int; } 42; }); // expected-warning {{switch condition has boolean value}} // expected-error {{consteval-only value outside an immediate function context}} // expected-error {{'c9' is initialized with a consteval-only value but is not declared constexpr}}
  __extension__ auto c10 = ({ info x = ^^int; 42; }); // expected-error {{'c10' is initialized with a consteval-only value but is not declared constexpr}}
  __extension__ auto c11 = ({ constexpr info x = ^^int; 42; });
  __extension__ auto c12 = ({ constexpr info x = ^^int; x == ^^void; }); // expected-error {{'c12' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{'x' is an immediate variable: its value has a consteval-only constituent}}
  __extension__ auto c13 = ({ constexpr info x = ^^int; x; }); // expected-error {{'c13' is initialized with a consteval-only value but is not declared constexpr}} // expected-note {{'x' is an immediate variable: its value has a consteval-only constituent}}
  __extension__ auto c14 = ({ cond ? ^^int : ^^void; }); // expected-error {{'c14' is initialized with a consteval-only value but is not declared constexpr}}
  __extension__ auto c15 = ({ true ? ^^int : ^^void; }); // expected-error {{'c15' is initialized with a consteval-only value but is not declared constexpr}}
  __extension__ auto c16 = ({ int i = 0; i; });
  __extension__ auto c17 = ({ ^^int; }); // expected-error {{'c17' is initialized with a consteval-only value but is not declared constexpr}}
  __extension__ constexpr auto c18 = ({ ^^int; });
  __extension__ constexpr bool c19 = ({ ^^int == ^^void; });
  __extension__ auto c20 = ({ [] { return ^^int == ^^void; } (); });
  __extension__ auto c21 = ({ struct S { info r; }; S{}.r; });
  __extension__ auto c22 = ({ using U = info; U{}; });
  __extension__ auto c23 = ({ using U = decltype(^^int); U{}; });
  __extension__ auto c24 = ({ using U = decltype(^^int); U u = ^^int; u; }); // expected-error {{'c24' is initialized with a consteval-only value but is not declared constexpr}}
  __extension__ auto c25 = ({ if constexpr (false) ^^int; 42; });
  __extension__ auto c26 = ({ if constexpr (true) ^^int; 42; }); // expected-error {{'c26' is initialized with a consteval-only value but is not declared constexpr}}
  __extension__ auto c27 = ({ if consteval { 42; } else { ^^int; } 42; }); // expected-error {{consteval-only value outside an immediate function context}} // expected-error {{'c27' is initialized with a consteval-only value but is not declared constexpr}}
  __extension__ auto c28 = ({ if ! consteval { 42; } else { ^^int; } 42; });
}
