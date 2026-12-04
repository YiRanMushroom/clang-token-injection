// Converted from gcc/testsuite/g++.dg/decorators/integration-round-d.C by dg2lit.py
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -fmetaclass -fproc-macro -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// expected-no-diagnostics
// Integration (decorators-2 with the mainline round 2026-12-02 d): has_definition asked by decorators (before the body is parsed) and by on_finalize metafunctions on real functions; decltype of a macro call in a decorated declaration; X1 tokens of code parsed from injected tokens (marked expansion locations) through source_text_of

#include <meta>
#include <string_view>
#include <type_traits>

using seq = std::meta::token_sequence;
using namespace std::literals;

// has_definition from a decorator: it runs on the real function after its
// declarator, before its body is parsed; a function definition counts
// (also a member function defined in its class, whose body waits for the
// end of the class).
consteval std::meta::decorator_result def_flag(std::meta::info f)
{
  return std::meta::define_outside(^^{
    constexpr int \(std::meta::id(identifier_of(f), "_flag"))
      = \(std::meta::reflect_constant(std::meta::has_definition(f) ? 1 : 0));
  });
}
@def_flag constexpr int defined() { return 5; }
@def_flag int declared();
struct T {
  @def_flag int tm() { return 1; }
  @def_flag int tn();
};
static_assert(defined_flag == 1 && declared_flag == 0);
static_assert(tm_flag == 1 && tn_flag == 0);

// has_definition from an on_finalize metafunction: runs on the real
// function after its declaration; a member function defined in its class
// counts.
consteval void note_def_fin(std::meta::info f)
{
  std::meta::queue_injection(^^{
    constexpr bool \(std::meta::id(identifier_of(f), "_has_def"))
      = \(std::meta::reflect_constant(std::meta::has_definition(f)));
  });
}
consteval std::meta::decorator_result note_def(std::meta::info) { return std::meta::on_finalize(^^note_def_fin); }
@note_def constexpr int g1() { return 1; }
@note_def int g2(int);
struct S {
  @note_def int m() { return 1; }
  @note_def int n();
};
static_assert(g1_has_def && !g2_has_def && m_has_def && !n_has_def);

// decltype of a macro call (tentative parse, then the declared type of the
// expansion) in a decorated declaration.
struct A { int v; };
A a_obj;
consteval auto name_a(seq, seq) -> seq { return ^^{ a_obj }; }
consteval std::meta::decorator_result same(std::meta::info) { return std::meta::keep(); }
@same decltype(name_a!()) h1();
@same decltype((name_a!())) h2();
static_assert(std::is_same_v<decltype(h1()), A>);
static_assert(std::is_same_v<decltype(h2()), A&>);

// X1 records classes parsed from injected tokens (decorators-2); their
// tokens carry marked locations (mainline) and source_text_of still sees
// one piece of the literal.
consteval { std::meta::queue_injection(^^{ struct Inj { int a; int b; }; }); }
static_assert(std::meta::source_text_of(
		std::meta::member_specification_tokens_of(
		  std::meta::class_definition_of(^^Inj))) == "int a; int b;"sv);
