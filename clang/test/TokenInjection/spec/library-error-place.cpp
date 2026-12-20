// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
//
// An exception of the library that escapes a required constant evaluation (a
// std::meta::exception, or a class described by its what() thrown in a system
// header, as std::exception and its derived classes are) is reported as the
// error, its what() the text, at the user's code, without the frames of the
// library. One thrown in user code keeps the usual report.
#include <meta>
#include <exception>
using namespace std::meta;

consteval int no_name() { return identifier_of(^^int).size(); } // #call expected-note 9 {{in call to 'identifier_of(^^int)'}}

static_assert(no_name() == 0); // expected-error@#call 9 {{reflection with has_identifier false}}
// expected-note@-1 {{in call to 'no_name()'}}

template <int N> struct X {};
X<no_name()> x; // expected-note {{in call to 'no_name()'}}
void arrays() {
  int a[no_name()]; // expected-note {{in call to 'no_name()'}}
  if constexpr (no_name() > 0) {} // expected-note {{in call to 'no_name()'}}
  switch (0) {
  case no_name(): // expected-note {{in call to 'no_name()'}}
    break;
  }
}
enum E { A = no_name() }; // expected-note {{in call to 'no_name()'}}
void nx() noexcept(no_name() > 0); // expected-note {{in call to 'no_name()'}}
struct Ex {
  explicit(no_name() > 0) Ex(int); // expected-note {{in call to 'no_name()'}}
};
int imm = no_name(); // expected-note {{in call to 'no_name()'}}

// Another exception of the library: a std::exception, and a class that has a
// what() and no base (std::meta::bad_wire without constexpr exceptions).
# 1 "library.h" 1 3
namespace lib {
struct failure : std::exception {
  constexpr const char *what() const noexcept override { return "the library failed"; }
};
constexpr int fail() { throw failure(); }
struct plain {
  constexpr const char *what() const noexcept { return "plain failed"; }
};
constexpr int fail_plain() { throw plain(); }
}
# 49 "library-error-place.cpp" 2
constexpr int a = lib::fail(); // expected-error {{the library failed}} expected-note {{in call to 'fail()'}}
constexpr int a2 = lib::fail_plain(); // expected-error {{plain failed}} expected-note {{in call to 'fail_plain()'}}
constexpr int f_wire() { return wire_data(1).size(); } // expected-error {{cannot take the size of a 'std::meta::wire_data' that is not a list}} expected-note {{in call to 'wire_data(1).size()'}}
constexpr int a3 = f_wire(); // expected-note {{in call to 'f_wire()'}}

// One thrown in user code.
struct mine : std::exception {
  constexpr const char *what() const noexcept override { return "mine failed"; }
};
constexpr int user_fail() { throw mine(); } // expected-note {{uncaught exception of type 'mine': 'mine failed'}}
constexpr int b = user_fail(); // expected-error {{constexpr variable 'b' must be initialized by a constant expression}} expected-note {{in call to 'user_fail()'}}

// A library function's own failure in a macro, at the call.
using seq = token_sequence;
consteval seq eat_impl(seq, seq) {
  auto p = current_input();
  queue_resume_at(next_input(p)); // expected-note {{in call to 'queue_resume_at(}}
  return ^^{ };
}
consteval eat_one!(...) = eat_impl;
int y = (eat_one!() (1 + 2) ); // expected-error {{the tokens to remove do not have paired brackets}} expected-note {{in call to 'eat_impl(}}
