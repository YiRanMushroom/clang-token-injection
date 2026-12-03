// RUN: %clang_cc1 -std=c++2c -fexperimental-new-constant-interpreter -verify %s
// expected-no-diagnostics

// A pointer object re-created in place (std::construct_at) while the previous
// one is still alive in the interpreter's view: a trivially destructible
// object whose "reset" runs no destructor, as libstdc++'s
// __non_propagating_cache in views::cache_latest. The pointer stored there is
// registered with the block it points to and must not be constructed again
// over itself.

namespace std {
using size_t = decltype(sizeof(0));
}
void *operator new(std::size_t, void *p) noexcept;
template <class T, class... A> constexpr T *construct_at(T *p, A &&...a) {
  return ::new ((void *)p) T(static_cast<A &&>(a)...);
}

constexpr int arr[] = {1, 2, 3};

struct Cache {
  union {
    const int *p;
  };
  bool engaged = false;
  constexpr void emplace(const int *q) {
    construct_at(&p, q);
    engaged = true;
  }
  constexpr void reset() { engaged = false; }
};

constexpr int sum() {
  Cache c;
  int s = 0;
  for (int i = 0; i != 3; ++i) {
    c.reset();
    c.emplace(&arr[i]);
    s += *c.p;
  }
  return s;
}
static_assert(sum() == 6);

constexpr int element() {
  const int *ps[2];
  construct_at(&ps[1], &arr[0]);
  construct_at(&ps[1], &arr[2]);
  return *ps[1];
}
static_assert(element() == 3);
