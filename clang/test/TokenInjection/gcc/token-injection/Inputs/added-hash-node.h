// Shared by added-hash-node.C and added-hash-node-b.C: a class of the
// global module to which each translation unit adds its own nested class
// Node (from its node ()), and a function with Node in its signature that
// each defines.

struct S {
  int x = 1;
  consteval { std::meta::queue_injection (node ()); }
};

int use (S::Node);
