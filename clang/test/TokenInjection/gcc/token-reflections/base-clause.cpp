// Converted from gcc/testsuite/g++.dg/token-reflections/base-clause.C by dg2lit.py
// XFAIL: *
// clang: needs the token reflection functions (T7-REC).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// project extension X1 — base_clause_tokens_of(class definition): the base-clause as written, without the colon

#include <meta>
#include <string_view>
#include <type_traits>

struct Base { int b = 1; };
struct Other {};
template <class T> struct Mixin { T mixed{}; };
namespace N { struct Deep {}; }

struct NoBases { int v; };
struct One : Base { int o; };
struct Many : public Base, private Mixin<int>, protected virtual Other, virtual public N::Deep { };
class Final final : Base, public ::Other { };
struct [[maybe_unused]] Attr : [[]] Base { };
struct Outer { struct In; };
struct Outer::In : Base, Other { };                // defined out of line
struct Declared;
using Alias = One;

consteval std::meta::token_sequence bases(std::meta::info c) {
  return base_clause_tokens_of(class_definition_of(c));
}

static_assert(std::is_same_v<decltype(base_clause_tokens_of(class_definition_of(^^One))),
			     std::meta::token_sequence>);
static_assert(bases(^^NoBases).empty());
static_assert(bases(^^NoBases) == ^^{ });
static_assert(bases(^^Base).empty());
static_assert(bases(^^One) == ^^{ Base });           // no colon
static_assert(bases(^^Alias) == ^^{ Base });
static_assert(bases(^^Many)
	      == ^^{ public Base, private Mixin<int>, protected virtual Other, virtual public N::Deep });
static_assert(bases(^^Final) == ^^{ Base, public ::Other });   // `final' is not part of it
static_assert(bases(^^Attr) == ^^{ [[]] Base });
static_assert(bases(^^Outer::In) == ^^{ Base, Other });
static_assert(std::string_view(display_string_of(bases(^^Many)))
	      == "public Base, private Mixin<int>, protected virtual Other, virtual public N::Deep");

// A local class and a union.
consteval bool local() {
  struct L : Base { };
  union U { int i; };
  return bases(^^L) == ^^{ Base } && bases(^^U).empty();
}
static_assert(local());

// Templates: the base-clause of the definition that is used, as written.
template <class T, class... Bs>
struct Tmpl : Mixin<T>, Bs... { };
template <class T, class... Bs>
struct Tmpl<T*, Bs...> : private Mixin<T*>, public Tmpl<T, Bs...>::type_that_is_never_looked_up { };
template <>
struct Tmpl<char> : Other { };
template <class T> struct Rootless { T t; };

static_assert(bases(^^Tmpl) == ^^{ Mixin<T>, Bs... });
static_assert(bases(^^Tmpl<int>) == ^^{ Mixin<T>, Bs... });               // not `Mixin<int>'
static_assert(bases(^^Tmpl<int, Base, Other>) == ^^{ Mixin<T>, Bs... });  // the pack stays a pack
static_assert(bases(^^Tmpl<char>) == ^^{ Other });                        // explicit specialization
static_assert(bases(^^Rootless).empty());
static_assert(bases(^^Rootless<int>).empty());
// The partial specialization, through a class that is not instantiated here.
template <class T> struct UsesPartial : Tmpl<T*> { };
static_assert(bases(^^UsesPartial) == ^^{ Tmpl<T*> });
template <class T> struct P { };
template <class T> struct P<T*> : private Mixin<T*>, Base { };
static_assert(bases(^^P<int>).empty());
static_assert(bases(^^P<int*>) == ^^{ private Mixin<T*>, Base });

// Same throwing rules as member_specification_tokens_of.
consteval bool throws(std::meta::info r) {
  try { (void)base_clause_tokens_of(r); return false; }
  catch (const std::meta::exception&) { return true; }
}
static_assert(!throws(class_definition_of(^^One)));
static_assert(throws(^^One));
static_assert(throws(^^Base));
static_assert(throws(^^int));
static_assert(throws(std::meta::info{}));
static_assert(throws(function_body_of(^^local)));
static_assert(throws(bases_of(^^One, std::meta::access_context::unchecked())[0]));

// Mixin style: a new class with the bases and the members of another.
struct Src : public Base, private Mixin<long> {
  int s = 2;
  int sum() const { return s + b; }
};
consteval std::meta::token_sequence rebuild(std::string_view name, std::meta::info cls) {
  auto def = class_definition_of(cls);
  auto bs = base_clause_tokens_of(def);
  auto head = ^^{ struct \(std::meta::id(name)) };
  if (!bs.empty())
    head += ^^{ : \(bs) };
  return ^^{ \(head) { \(member_specification_tokens_of(def)) }; };
}
static_assert(rebuild("New", ^^Src)
	      == ^^{ struct New : public Base, private Mixin<long> { int s = 2; int sum() const { return s + b; } }; });
static_assert(rebuild("New2", ^^NoBases) == ^^{ struct New2 { int v; }; });

consteval { std::constexpr_print_str(display_string_of(rebuild("New", ^^Src))); }
// expected-note-re@-1 {{constexpr message: struct New : public Base, private Mixin<long> {{.}} int s = 2; int sum{{..}} const {{.}} return s {{.}} b; {{.}} {{.}};}}
