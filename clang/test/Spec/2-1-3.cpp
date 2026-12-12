// recon/spec/behavior.md 2.1, example 3: the tokens go where the block stands: a member, a statement.

// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators %s -o %t
// RUN: %t

#include <meta>
using namespace std::meta;
using seq = token_sequence;

struct P {
  consteval { queue_injection(^^{ int a; }); }     // a member of P
  int b;                                           // members in order: a, b
};

int g() {
  int r = 1;
  consteval { queue_injection(^^{ r = 7; }); }     // a statement of g
  return r;                                        // returns 7
}

static_assert(nonstatic_data_members_of(^^P, access_context::unchecked()).size() == 2);
static_assert(nonstatic_data_members_of(^^P, access_context::unchecked())[0] == ^^P::a);
static_assert(nonstatic_data_members_of(^^P, access_context::unchecked())[1] == ^^P::b);
int main() { return g() == 7 ? 0 : 1; }
