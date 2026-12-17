// FIX-BC-MEMCPY-OVERLAP: memcpy between two elements of one array is not an
// overlap. The bytecode evaluator compared the indices in the innermost array
// (a[0].buf and a[1].buf are both at index 0) instead of the byte ranges in
// the object; MSVC's std::string copy uses __builtin_memcpy, so
// ss[0] = std::move(ss[1]) failed in constant evaluation on that target.
// Ranges that do overlap still are an error.
// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify=both %s
// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify=both %s -fexperimental-new-constant-interpreter

struct S { char buf[16]; };
constexpr int f() {
  S a[2] = {{"abcdefg"}, {"hijklmn"}};
  __builtin_memcpy(a[0].buf, a[1].buf, 8);
  return a[0].buf[0];
}
static_assert(f() == 'h');

constexpr int g() {
  char b[2][16] = {"abcdefg", "hijklmn"};
  __builtin_memcpy(b[0], b[1], 8);
  return b[0][0];
}
static_assert(g() == 'h');

// Two fields of one object.
struct T { char x[8]; char y[8]; };
constexpr int h() {
  T t = {"abc", "xyz"};
  __builtin_memcpy(t.x, t.y, 4);
  return t.x[0];
}
static_assert(h() == 'x');

constexpr int overlap() { // both-error {{never produces a constant expression}}
  char b[2][16] = {"abcdefg", "hijklmn"};
  __builtin_memcpy(b[0], b[0] + 4, 8); // both-note 2{{overlapping memory regions}}
  return b[0][0];
}
static_assert(overlap() == 'e'); // both-error {{not an integral constant expression}} \
                                 // both-note {{in call to}}
