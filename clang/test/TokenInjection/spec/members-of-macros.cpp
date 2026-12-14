// recon/spec/behavior.md 5.4a: members_of of a namespace or a class gives its
// macro declarations, one reflection per declaration (each overload is one);
// is_macro tells them apart. identifier_of, has_identifier, display_string_of
// (the declaration as written), is_exported and add_module_export take them;
// every other query throws.

// REQUIRES: cxx-stdlib
// DEFINE: %{cc} = %clangxx %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection
// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %{cc} -fsyntax-only -Xclang -verify members.cpp
// RUN: %{cc} --precompile m.cppm -o m.pcm
// RUN: %{cc} -fmodule-file=m=m.pcm -fsyntax-only -Xclang -verify use.cpp

//--- members.cpp
#include <meta>
#include <string>
using namespace std::meta;
using seq = token_sequence;

consteval seq show_int(seq, seq a) { return ^^{ (\(a)) + 1 }; }
consteval seq show_double(seq, seq a) { return ^^{ (\(a)) * 2 }; }
consteval seq len_impl(seq o, seq) { return ^^{ (\(o)).size() }; }
template <class T> consteval seq first_impl(seq, seq a) { return ^^{ (\(a)).front() }; }
consteval seq plus_impl(seq a, seq b) { return ^^{ (\(a)) - (\(b)) }; }

namespace n {
int before;
consteval show!(int) = show_int;
consteval show!(double)   =   show_double;   // whitespace runs become one space
consteval len!(this auto&&, ...) = len_impl;
template <class T> consteval first!(T) = first_impl<T>;
struct S {};
consteval operator+(S, S) = plus_impl;
int after;
} // namespace n

consteval std::string kinds(info ns) {
  std::string s;
  for (info m : members_of(ns, access_context::unchecked())) {
    s += is_macro(m) ? "M:" : "-:";
    s += has_identifier(m) ? identifier_of(m) : std::string_view("?");
    s += " ";
  }
  return s;
}
static_assert(kinds(^^n) == "-:before M:show M:show M:len M:first -:S M:? -:after ");

consteval info nth_macro(info ns, int i) {
  for (info m : members_of(ns, access_context::unchecked()))
    if (is_macro(m) && i-- == 0)
      return m;
  return {};
}
static_assert(display_string_of(nth_macro(^^n, 0)) == "consteval show!(int) = show_int");
static_assert(display_string_of(nth_macro(^^n, 1)) == "consteval show!(double) = show_double");
static_assert(display_string_of(nth_macro(^^n, 2)) == "consteval len!(this auto&&, ...) = len_impl");
static_assert(display_string_of(nth_macro(^^n, 3)) == "template <class T> consteval first!(T) = first_impl<T>");
static_assert(display_string_of(nth_macro(^^n, 4)) == "consteval operator+(S, S) = plus_impl");
static_assert(nth_macro(^^n, 0) != nth_macro(^^n, 1) && nth_macro(^^n, 0) == nth_macro(^^n, 0));
// Predicates are false for a macro reflection.
static_assert(!is_function(nth_macro(^^n, 0)) && !is_function_template(nth_macro(^^n, 3)) &&
              !is_operator_function(nth_macro(^^n, 4)) && !has_internal_linkage(nth_macro(^^n, 0)));
// Not in a module: not exported.
static_assert(!is_exported(nth_macro(^^n, 0)));

// lookup finds a macro without '!' as the same macro reflection.
consteval seq one_impl(seq, seq) { return ^^{ 1 }; }
namespace lk { consteval one(...) = one_impl; }
static_assert(is_macro(lookup(^^lk, "one")) && !is_function(lookup(^^lk, "one")));
static_assert(lookup(^^lk, "one") == members_of(^^lk, access_context::unchecked())[0]);

// Members of a class.
struct C {
  int x;
  consteval show!(int) = show_int;
};
static_assert(kinds(^^C).starts_with("-:x M:show "));

// Every other query throws.
constexpr auto t = type_of(nth_macro(^^n, 0));   // expected-error {{must be initialized by a constant expression}}
// expected-note@* 1+ {{}}
constexpr auto p = parent_of(nth_macro(^^n, 0)); // expected-error {{must be initialized by a constant expression}}

//--- m.cppm
module;
#include <meta>
export module m;
using namespace std::meta;
using seq = token_sequence;
consteval seq show_int(seq, seq a) { return ^^{ (\(a)) + 1 }; }
export namespace n {
consteval shown!(int) = show_int;
}
namespace n {
consteval hidden!(int) = show_int;
consteval later!(int) = show_int;
}
consteval {
  for (info m : members_of(^^n, access_context::unchecked()))
    if (is_macro(m) && identifier_of(m) == "later")
      add_module_export(m);
}
static_assert([] consteval {
  int exported = 0;
  for (info m : members_of(^^n, access_context::unchecked()))
    exported += is_macro(m) && is_exported(m);
  return exported;
}() == 2);

//--- use.cpp
import m;
static_assert(n::shown!(1) == 2);
static_assert(n::later!(2) == 3);
int x = n::hidden!(1);   // expected-error {{}}
// expected-note@* 0+ {{}}
