// recon/spec/behavior.md 17.1, example 7: gtl::take_block takes the block written right after the macro call.

// REQUIRES: cxx-stdlib-run
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note -DERRORS %s
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators %s -o %t
// RUN: %t

#include <gtl/tokens>
#include <mutex>
#include <type_traits>
using namespace std::meta;
using seq = token_sequence;

// The first two declarations of the example are the synopsis of the library:
//   struct taken_block { token_sequence body; bool found; };   // body: the tokens inside the braces
//   consteval taken_block take_block();
static_assert(std::is_same_v<decltype(gtl::taken_block::body), token_sequence>);
static_assert(std::is_same_v<decltype(gtl::taken_block::found), bool>);
static_assert(std::is_same_v<decltype(gtl::take_block), gtl::taken_block()>);

// What the example leaves out.
consteval void error(const char *msg) { throw msg; }
std::mutex mtx;
int counter = 0;

consteval seq locked_impl(seq, seq mtx) {
  auto [body, found] = gtl::take_block();
  if (!found) error("locked!: a block must follow");
  return ^^{ { std::lock_guard _g(\(mtx)); \(body) } };
}
consteval locked!(...) = locked_impl;

void f() { locked!(mtx) { ++counter; } }   // reads as:  { std::lock_guard _g(mtx); ++counter; }

// reads as: the tokens locked_impl returns for that call. In a consteval block take_block takes the block
// written after the consteval block, so the same call can be made there and its result compared.
void reads_as() {
  consteval {
    if (locked_impl(^^{ }, ^^{ mtx }) != ^^{ { std::lock_guard _g(mtx); ++counter; } })
      throw 1;
  } { ++counter; }
}

// a `{` next: its contents (the tokens inside the braces), and the block is not read again;
// otherwise {{}, false}, nothing skipped.
consteval seq probe_impl(seq, seq expected) {
  auto b = gtl::take_block();
  if (!b.found)
    return b.body.empty() ? ^^{ 0 } : ^^{ -1 };
  return b.body == expected ? ^^{ 1 } : ^^{ 2 };
}
consteval probe!(...) = probe_impl;
constexpr int no_block = probe!() + 5;                                    // nothing skipped: 0 + 5
constexpr int with_block = probe!(a b { c } d;) { a b { c } d; } + 5;     // the block is gone: 1 + 5
static_assert(no_block == 5 && with_block == 6);

#ifdef ERRORS
void g() { locked!(mtx); }                 // expected-error {{expansion of macro 'locked!' is not a constant expression}} expected-note@*:* {{locked!: a block must follow}}
#endif

int main() {
  f();                                     // the block ran once, with the mutex held and released again
  if (counter != 1 || !mtx.try_lock())
    return 1;
  mtx.unlock();
  reads_as();                              // the block after the consteval block was taken: it does not run
  return counter == 1 ? 0 : 2;
}
