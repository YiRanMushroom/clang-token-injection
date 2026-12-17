// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

// Spec 0.3a (P3294 4c1a3df), 3.9: an inserted token is located at the
// construct that inserted it, ultimately one written in the source: a
// block's consteval, a macro call's name, a decorator's '@'; wherever the
// tokens end up (a namespace, define_outside); in a template, where it is
// written in the template. The literals are on other lines than the
// constructs.
#include <meta>
#include <source_location>
using namespace std::meta;
using seq = token_sequence;
#define LINE std::source_location::current().line()

// A block: in place and into a namespace.
namespace target {}
consteval {                                               // line 19
  queue_injection(^^{
    constexpr unsigned in_place = std::source_location::current().line();
  });
  queue_injection(^^target, ^^{
    constexpr unsigned into_ns = std::source_location::current().line();
    void nsf();
  });
}
static_assert(in_place == 19);
static_assert(target::into_ns == 19);
static_assert(source_location_of(^^target::nsf).line() == 19);

// A block that calls a helper: still the block.
consteval void helper() {
  queue_injection(^^{ constexpr unsigned via_helper = std::source_location::current().line(); });
}
consteval { helper(); }                                   // line 36
static_assert(via_helper == 36);

// A macro call: its name.
consteval seq where_impl(seq, seq) {
  return ^^{
    std::source_location::current().line()
  };
}
consteval where!(...) = where_impl;
constexpr unsigned at_call = where!();                    // line 46
static_assert(at_call == 46);

// A decorator: its '@'; add_members and define_outside.
consteval decorator_result members(info) {
  return add_members(^^{
    static constexpr unsigned member_line = std::source_location::current().line();
  });
}
consteval decorator_result outside(info) {
  return define_outside(^^{
    constexpr unsigned outside_line = std::source_location::current().line();
  });
}
@members struct M {};                                     // line 60
@outside struct O {};                                     // line 61
static_assert(M::member_line == 60);
static_assert(outside_line == 61);

// In a template: where written in the template, at every instantiation.
template <class T> struct Tm {
  consteval {                                             // line 67
    queue_injection(^^{
      static constexpr unsigned t_line = std::source_location::current().line();
    });
  }
};
static_assert(Tm<int>::t_line == 67 && Tm<long>::t_line == 67);

// A C macro expanded in the literal: its tokens are inserted tokens too.
consteval {                                               // line 76
  queue_injection(^^{
    constexpr unsigned c_macro = LINE;
  });
}
static_assert(c_macro == 76);

// queue_injection in a macro implementation: the macro call's name.
namespace mtarget {}
consteval seq mq_impl(seq, seq) {
  queue_injection(^^mtarget, ^^{
    constexpr unsigned from_macro = std::source_location::current().line();
  });
  return ^^{ 0 };
}
consteval mq!(...) = mq_impl;
constexpr int mq_use = mq!();                             // line 92
static_assert(mtarget::from_macro == 92);

// What an on_substitution hook inserts: where the specialization was first
// formed (spec 0.3a, 12.3).
consteval void sub_mk(info) {
  queue_injection(^^::, ^^{
    constexpr unsigned from_substitution = std::source_location::current().line();
  });
}
consteval decorator_result sub_hook(info) { return on_substitution(^^sub_mk); }
@sub_hook template <class T> struct SubBox { T v; };
SubBox<int> sub_formed;                                   // line 104
static_assert(from_substitution == 104);
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators -fsyntax-only -Xclang -verify %s
