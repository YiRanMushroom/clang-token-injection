// RUN: %clang_cc1 -std=c++26 -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fexperimental-new-constant-interpreter -fsyntax-only -verify %s

// The expansion-initializer of a constexpr expansion statement is manifestly
// constant-evaluated: a consteval call in it does not make the enclosing
// function immediate, also when the initializer is dependent and is only
// checked at instantiation (as GCC). Here mk() returns an object owning heap
// memory, so mk(...) alone is not a constant expression (and range() is
// not consteval, so it is not a subexpression of an immediate
// invocation); the whole initializer is.

// expected-no-diagnostics

struct Box {
  int *p;
  constexpr ~Box() { delete p; }
};
consteval Box mk(int v) { return Box{new int(v)}; }

// An iterating range over static storage (begin/end must be constants).
constexpr int table[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
struct R {
  const int *b, *e;
  constexpr const int *begin() const { return b; }
  constexpr const int *end() const { return e; }
};
constexpr R range(const Box &b) { return R{table + *b.p, table + *b.p + 2}; }

// Iterating, dependent initializer.
template <typename T> constexpr int iter(T v) {
  int s = 0;
  template for (constexpr int e : range(mk(sizeof(T))))
    s += e * v;
  return s;
}

// Iterating, non-dependent initializer inside a template.
template <typename T> constexpr int iter_nd(T v) {
  int s = 0;
  template for (constexpr int e : range(mk(4)))
    s += e * v;
  return s;
}

// Called with a runtime argument: none of them may be immediate.
int use(int x) { return iter(x) + iter_nd(x); }

static_assert(iter(1) == 4 + 5);
static_assert(iter_nd(2) == 2 * (4 + 5));
