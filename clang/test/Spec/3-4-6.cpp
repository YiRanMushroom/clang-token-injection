// recon/spec/behavior.md 3.4, example 6: a receiver counts as one more position, in front of the others, ranked the same way.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

// Added: the implementations; each gives another result.
constexpr int chosen(int n) { return n; }
consteval seq tag_base(seq, seq)    { return ^^{ chosen(1) }; }
consteval seq tag_derived(seq, seq) { return ^^{ chosen(2) }; }
consteval seq tag_any(seq, seq)     { return ^^{ chosen(3) }; }

struct Base { };  struct Derived : Base { };
consteval tag!(this const Base&)    = tag_base;
consteval tag!(this const Derived&) = tag_derived;
consteval tag!(this auto&&, ...)    = tag_any;

void use() {   // added: a function around the statements
const Derived cd;
cd.tag!();                   // tag_derived: it and the template both bind exactly, and the non-template wins;
                             //   tag_base needs a conversion to the base
static_assert(cd.tag!() == 2);
Derived d;
d.tag!();                    // tag_any: `auto&&` becomes Derived&, which binds better than const Derived&
static_assert(d.tag!() == 3);
}
