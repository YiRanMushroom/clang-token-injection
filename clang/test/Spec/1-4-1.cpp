// recon/spec/behavior.md 1.4, example 1: a plain name is looked up where the tokens are read; a reflection keeps its entity.

// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fdecorators %s -o %t
// RUN: %t

#include <meta>
using namespace std::meta;
using seq = token_sequence;

int x = 1;
constexpr seq use_x = ^^{ x };             // x is NOT looked up here: a plain name is only a token

namespace other {
  int x = 2;
  int y = (consteval { queue_injection(use_x); });      // 2: the name is looked up where the tokens are read
}

constexpr seq use_gx = ^^{ \(^^::x) };     // a reflection, not a name
namespace other {
  int z = (consteval { queue_injection(use_gx); });     // 1: a reflection keeps its entity
}

int main() { return other::y == 2 && other::z == 1 ? 0 : 1; }
