// Converted from gcc/testsuite/g++.dg/token-reflections/class-key.C by dg2lit.py
// XFAIL: *
// clang: needs the token reflection functions (T7-REC).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -Xclang -ftoken-reflections -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
// project extension X1 — class_key_of(class definition): the class-key the definition was written with

#include <meta>
#include <string_view>
#include <type_traits>

using std::meta::class_key;

class C { int hidden; };
struct S { int open; };
union U { int i; float f; };
struct FwdAsStruct;
class FwdAsStruct { };                       // the definition says `class'
class FwdAsClass;
struct FwdAsClass { };                       // the definition says `struct'
struct Outer { class In { }; union Un { int i; }; struct Later; };
class Outer::Later { };
using Alias = C;

consteval class_key key(std::meta::info c) { return class_key_of(class_definition_of(c)); }

static_assert(std::is_same_v<decltype(class_key_of(class_definition_of(^^C))), class_key>);
static_assert(std::is_enum_v<class_key>);
static_assert(class_key::class_ != class_key::struct_ && class_key::struct_ != class_key::union_);
static_assert(key(^^C) == class_key::class_);
static_assert(key(^^S) == class_key::struct_);
static_assert(key(^^U) == class_key::union_);
static_assert(key(^^Alias) == class_key::class_);
// The key of the definition, not of an earlier declaration.
static_assert(key(^^FwdAsStruct) == class_key::class_);
static_assert(key(^^FwdAsClass) == class_key::struct_);
static_assert(key(^^Outer::In) == class_key::class_);
static_assert(key(^^Outer::Un) == class_key::union_);
static_assert(key(^^Outer::Later) == class_key::class_);

consteval bool local() {
  class L { };
  struct M { };
  return key(^^L) == class_key::class_ && key(^^M) == class_key::struct_;
}
static_assert(local());

// Templates: the key of the definition that is used.
template <class T> struct Tmpl { T t; };
template <class T> class Tmpl<T*> { T* p; };
template <> class Tmpl<long> { long l; };

static_assert(key(^^Tmpl) == class_key::struct_);
static_assert(key(^^Tmpl<int>) == class_key::struct_);
static_assert(key(^^Tmpl<int*>) == class_key::class_);     // partial specialization
static_assert(key(^^Tmpl<long>) == class_key::class_);     // explicit specialization
template <class T> struct Holder { class In { T t; }; };
static_assert(key(^^Holder<int>::In) == class_key::class_);

// Same throwing rules as member_specification_tokens_of.
consteval bool throws(std::meta::info r) {
  try { (void)class_key_of(r); return false; }
  catch (const std::meta::exception&) { return true; }
}
static_assert(!throws(class_definition_of(^^C)));
static_assert(throws(^^C));
static_assert(throws(^^U));
static_assert(throws(^^int));
static_assert(throws(std::meta::info{}));
static_assert(throws(function_body_of(^^local)));

// Rebuilding a class with its own key keeps the default access.
struct Base { };
class Priv : Base { int secret = 1; int peek() const { return secret; } };
struct Pub : Base { int shown = 2; };

consteval std::meta::token_sequence rebuild(std::string_view name, std::meta::info cls) {
  auto def = class_definition_of(cls);
  std::meta::token_sequence head;
  switch (class_key_of(def)) {
    case class_key::class_: head = ^^{ class }; break;
    case class_key::struct_: head = ^^{ struct }; break;
    case class_key::union_: head = ^^{ union }; break;
  }
  head += ^^{ \(std::meta::id(name)) };
  if (auto bs = base_clause_tokens_of(def); !bs.empty())
    head += ^^{ : \(bs) };
  return ^^{ \(head) { \(member_specification_tokens_of(def)) }; };
}
static_assert(rebuild("P2", ^^Priv)
	      == ^^{ class P2 : Base { int secret = 1; int peek() const { return secret; } }; });
static_assert(rebuild("Q2", ^^Pub) == ^^{ struct Q2 : Base { int shown = 2; }; });
static_assert(rebuild("U2", ^^U) == ^^{ union U2 { int i; float f; }; });

consteval { std::constexpr_print_str(display_string_of(rebuild("P2", ^^Priv))); }
// expected-note-re@-1 {{constexpr message: class P2 : Base {{.}} int secret = 1; int peek{{..}} const {{.}} return secret; {{.}} {{.}};}}
