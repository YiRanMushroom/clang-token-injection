// recon/spec/behavior.md 3.10, example 1: a macro declared without ! is called by writing its name alone.

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
using seq = std::meta::token_sequence;
using namespace std::meta;

// Added: the two implementations. Each result tells which arguments the
// implementation got.
constexpr int cleared(int n) { return n; }
consteval seq triangles_impl(seq receiver, seq args) {
  if (!receiver.empty()) throw "receiver";
  if (args.empty()) return ^^{ 0x0004 };          // GL_TRIANGLES
  if (args == ^^{ ( ) }) return ^^{ 0x4000 };     // GL_TRIANGLES!()
  throw "args";
}
consteval seq clear_impl(seq receiver, seq args) {
  if (!receiver.empty()) throw "receiver";
  return args == ^^{ ( GL_COLOR_BUFFER_BIT ) } ? ^^{ cleared(1) } : ^^{ cleared(0) };
}

consteval GL_TRIANGLES(...) = triangles_impl;     // no !: the parameter list must be (...)
consteval glClear(...) = clear_impl;

// Changed for the check: constexpr.
constexpr int mode = GL_TRIANGLES;                           // a call; the implementation gets no arguments
static_assert(mode == 0x0004);
void use() {   // added: a function around the statement
glClear(GL_COLOR_BUFFER_BIT);                      // a call; the implementation gets `( GL_COLOR_BUFFER_BIT )`
}
static_assert(glClear(GL_COLOR_BUFFER_BIT) == 1);
constexpr int also = GL_TRIANGLES!();                        // OK: the ! form calls the same macro
static_assert(also == 0x4000);
