// REQUIRES: cxx-stdlib
// RUN: %clangxx %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection %s -o %t && %t
// RUN: %clangxx %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support %s -o %t2 && %t2
//
// SWEEP-STUDY-BUGS (siblings of FIX-16A-STATEMENT-JUMP-BRANCH, spec 16a): a
// value 'if' whose other branch is a jump written as a statement: break in
// a switch, return in an else-if chain, break and continue in while and do
// loops, nested value ifs, a branch of several statements ending in return;
// in constant evaluation and at run time.
constexpr int sw(int c) {
  int r = 0;
  switch (c) {
  case 1:
    r = ({ if (c == 1) { 10 } else { break; } });
    break;
  default:
    r = -1;
  }
  return r;
}
constexpr int chain(int c) {
  return ({ if (c == 0) { 1 } else if (c == 1) { return 50; } else { 3 } });
}
constexpr int loops() {
  int s = 0, i = 0;
  while (true) { s += ({ if (i < 3) { i++ } else { break; } }); }
  do { s += ({ if (i < 5) { i++ } else { continue; } }); } while (i < 5);
  return s;          // 0 + 1 + 2 + 3 + 4
}
constexpr int nested(int c) {
  return ({ if (c > 0) { ({ if (c > 1) { 2 } else { return 9; } }) } else { return 8; } });
}
constexpr int multi(int c) {
  return ({ if (c) { 1 } else { int k = c + 4; return k; } });
}
static_assert(sw(1) == 10 && sw(2) == -1);
static_assert(chain(0) == 1 && chain(1) == 50 && chain(2) == 3);
static_assert(loops() == 10);
static_assert(nested(2) == 2 && nested(1) == 9 && nested(0) == 8 && multi(0) == 4 && multi(1) == 1);
// The same at run time.
int rt(int c) { return chain(c) + nested(c) + multi(c) + sw(c); }
int main() { return rt(1) == 50 + 9 + 1 + 10 ? 0 : 1; }
