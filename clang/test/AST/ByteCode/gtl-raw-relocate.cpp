// The ByteCode primitive behind relocate and relocate_range (recon/spec/behavior.md 17.6): objects of
// the evaluator move bit for bit and every pointer into them follows,
// including a short string's pointer to its own buffer.
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Xclang -verify %s -fexperimental-new-constant-interpreter
// expected-no-diagnostics

#include <memory>
#include <string>

consteval bool strings() {
  std::allocator<std::string> a;
  std::string *src = a.allocate(3), *dst = a.allocate(4);
  std::construct_at(src + 0, "short");
  std::construct_at(src + 1, "a string too long for any short-string buffer");
  std::construct_at(src + 2, "x");
  std::string *keep = src + 1;   // a pointer into the moved objects
  std::string *src_end = src + 3; // one past them: stays with the old storage
  __builtin_meta_raw_relocate(dst + 1, src, 3);
  bool ok = dst[1] == "short" && dst[2].size() == 45 && dst[3] == "x" &&
            keep == dst + 2 && *keep == dst[2];
  dst[1] += "er";          // the moved short string's buffer is its own
  ok = ok && dst[1] == "shorter";
  // Within one storage, overlapping: shift left by one.
  __builtin_meta_raw_relocate(dst, dst + 1, 3);
  ok = ok && dst[0] == "shorter" && dst[2] == "x" && keep == dst + 1;
  std::destroy(dst, dst + 3);
  a.deallocate(src_end - 3, 3);
  a.deallocate(dst, 4);
  return ok;
}
static_assert(strings());

struct Node { int v; Node *self; int *other; };
consteval bool pointers() {
  std::allocator<Node> a;
  int x = 7;
  Node *src = a.allocate(2), *dst = a.allocate(2);
  std::construct_at(src, Node{1, nullptr, &x});
  src->self = src;
  std::construct_at(src + 1, Node{2, src, &x});
  Node *end = src + 2;
  __builtin_meta_raw_relocate(dst, src, 2);
  bool ok = dst[0].self == dst && dst[1].self == dst && *dst[1].other == 7;
  a.deallocate(end - 2, 2);
  std::destroy(dst, dst + 2);
  a.deallocate(dst, 2);
  return ok;
}
static_assert(pointers());
