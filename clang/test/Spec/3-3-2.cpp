// recon/spec/behavior.md 3.3, example 2: receiver is the expression written before . or ->; empty when there is none.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

#include <meta>
#include <string>
#include <type_traits>
using seq = std::meta::token_sequence;
using namespace std::meta;

@std::meta::macro
consteval seq len(seq receiver, seq) { return ^^{ (\(receiver)).size() }; }

// Added: make() and p. p is a string, not a pointer: the macro writes
// (p).size(), and -> is only spelling.
struct Named { std::string name; };
Named make();
std::string p;

std::string s;
auto n1 = s.len!();              // receiver = `s`
auto n2 = make().name.len!();    // receiver = `make().name`
auto n3 = -s.len!();             // receiver = `s`      (the minus is not part of it)
auto n4 = p->len!();             // receiver = `p`      (-> is only spelling: the macro decides what to do)
// With an empty receiver this len gives `().size()`: the expansion is not an
// expression. The spec's example has no "error" on this line.
auto n5 = len!();                // expected-error {{expected expression}}

static_assert(std::is_same_v<decltype(n1), std::size_t>);
static_assert(std::is_same_v<decltype(n2), std::size_t>);
static_assert(std::is_same_v<decltype(n3), std::size_t>);
static_assert(std::is_same_v<decltype(n4), std::size_t>);

// Added: the same calls with a macro that compares the receiver it gets with
// its argument.
@std::meta::macro
consteval seq receiver_is(seq receiver, seq expected) { return receiver == expected ? ^^{ 1 } : ^^{ 0 }; }
static_assert(s.receiver_is!(s) == 1);
static_assert(make().name.receiver_is!(make().name) == 1);
static_assert(-s.receiver_is!(s) == -1);
static_assert(p->receiver_is!(p) == 1);
static_assert(receiver_is!() == 1);
static_assert(s.receiver_is!() == 0);
