// Converted from gcc/testsuite/g++.dg/token-injection/dump-pretty-string-of.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fproc-macro -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// std::meta::pretty_string_of (IMPLEMENTATION_NOTES, "Dumps"): the text of
// -fdump-lang-injection at compile time; display_string_of stays on one
// line.  note_at (ts) is a note at the first token of ts with that text.

#include <meta>

using seq = std::meta::token_sequence;
using std::meta::pretty_string_of;
using std::meta::display_string_of;

struct A { int x; };

constexpr seq body = ^^{ struct B { int x; int f() { if (x) { return 1; } return 0; } }; };
static_assert (pretty_string_of (body)
	       == "struct B {\n"
		  "  int x;\n"
		  "  int f() {\n"
		  "    if (x) {\n"
		  "      return 1;\n"
		  "    }\n"
		  "    return 0;\n"
		  "  }\n"
		  "};");
static_assert (display_string_of (body)
	       == "struct B { int x; int f() { if (x) { return 1; } return 0; } };");

// Braced lists, for and parentheses stay on one line.
static_assert (pretty_string_of (^^{ int a[] = {1, 2}; for (int i = 0; i < 2; ++i) f({i}); })
	       == "int a[] = {1, 2};\n"
		  "for (int i = 0; i < 2; ++i) f({i});");

// Entity tokens; a constant is the entity token of its reflection.
static_assert (pretty_string_of (^^{ \(^^A) a = {\(std::meta::reflect_constant(42))}; })
	       == "A /*entity*/ a = {std::meta::reflect_constant(42) /*entity*/};");
static_assert (display_string_of (^^{ \(^^A) a = {\(std::meta::reflect_constant(42))}; })
	       == "^^A a = {std::meta::reflect_constant(42)};");

consteval seq show (seq, seq args)
{
  std::meta::note_at (args);
  return ^^{ 0 };
} consteval show!(...) = show;
int q = show!(struct T { int a; });
// expected-note-re@-1 {{struct T {{[{]}}\n  int a;\n{{[}]}}}}
