// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify=both %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify=both -fexperimental-new-constant-interpreter %s
// both-no-diagnostics
//
// FIX-BC-RANGEFOR-CONTINUE-DTOR: the loop variable of a range-based for is
// destroyed once per iteration, before ++__begin, also after a continue or
// a break in the body (the ByteCode interpreter destroyed it a second time
// after a continue: "read of object outside its lifetime").

struct S {
  int *p;
  int *log;
  constexpr S(int v, int *log) : p(new int(v)), log(log) {}
  constexpr S(const S &o) : p(new int(*o.p)), log(o.log) {}
  constexpr ~S() {
    *log = *log * 10 + *p;
    delete p;
  }
};

consteval int cont() {
  int log = 0, n = 0;
  {
    S arr[] = {S(1, &log), S(2, &log), S(3, &log)};
    for (S s : arr) {
      if (*s.p == 2)
        continue;
      ++n;
    }
    log = log * 10;
  }
  return n * 100000000 + log;
}
// Copies destroyed 1, 2, 3; then the array 3, 2, 1.
static_assert(cont() == 2 * 100000000 + 1230321);

consteval int brk() {
  int log = 0, n = 0;
  {
    S arr[] = {S(1, &log), S(2, &log), S(3, &log)};
    for (S s : arr) {
      if (*s.p == 2)
        break;
      ++n;
    }
    log = log * 10;
  }
  return n * 100000000 + log;
}
static_assert(brk() == 1 * 100000000 + 120321);

// A by-value loop variable with a destructor, converted from the elements.
struct Str {
  char *d;
  constexpr Str(const char *s) : d(new char(*s)) {}
  constexpr Str(const Str &o) : d(new char(*o.d)) {}
  constexpr ~Str() { delete d; }
};
consteval int list() {
  int n = 0;
  const char *ops[] = {"+", "-", "+"};
  for (Str op : ops) {
    if (*op.d == '+')
      continue;
    ++n;
  }
  return n;
}
static_assert(list() == 1);

// Nested: a continue of the inner loop, a break of the outer.
consteval int nested() {
  int log = 0, n = 0;
  {
    S outer[] = {S(1, &log), S(2, &log)};
    S inner[] = {S(5, &log), S(6, &log)};
    for (S a : outer) {
      for (S b : inner) {
        if (*b.p == 5)
          continue;
        n += *a.p * *b.p;
      }
      if (*a.p == 1)
        break;
    }
    log = 0;
  }
  return n;
}
static_assert(nested() == 6);
