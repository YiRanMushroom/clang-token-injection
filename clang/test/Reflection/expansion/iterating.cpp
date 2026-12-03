// RUN: %clang_cc1 -std=c++26 -fexperimental-new-constant-interpreter -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -ftoken-injection -fexperimental-new-constant-interpreter -fsyntax-only -verify %s

// Iterating expansion statements (P1306R5) over the ranges that reflection
// produces: std::array-like objects and spans over static storage (the result
// of std::meta::define_static_array). Sema builds the iteration with
// Sema->Parser string injection (the handler shared with token injection),
// so the test runs with and without -ftoken-injection.

// expected-no-diagnostics

using size_t = decltype(sizeof 0);
using ptrdiff_t = decltype((int *)0 - (int *)0);

template <typename T, size_t N> struct Array {
  T data[N];
  constexpr const T *begin() const { return data; }
  constexpr const T *end() const { return data + N; }
};

template <typename T> struct Span {
  const T *ptr;
  size_t len;
  constexpr const T *begin() const { return ptr; }
  constexpr const T *end() const { return ptr + len; }
};

// What define_static_array returns: a span over an array with static storage.
constexpr int squares_storage[] = {1, 4, 9, 16};
constexpr Span<int> squares{squares_storage, 4};

// An iterator that is not a pointer.
struct CountIt {
  int v;
  constexpr int operator*() const { return v; }
  constexpr CountIt &operator++() {
    ++v;
    return *this;
  }
  constexpr bool operator!=(CountIt o) const { return v != o.v; }
  constexpr ptrdiff_t operator-(CountIt o) const { return v - o.v; }
  constexpr CountIt operator+(ptrdiff_t d) const { return {int(v + d)}; }
};
struct Iota {
  int lo, hi;
  constexpr CountIt begin() const { return {lo}; }
  constexpr CountIt end() const { return {hi}; }
};

template <int I> struct Tag {
  static constexpr int value = I;
};

constexpr Array<int, 3> arr{{1, 2, 3}};

constexpr int sum_array() {
  int s = 0;
  template for (constexpr int x : arr)
    s += Tag<x>::value; // x is a constant
  return s;
}
static_assert(sum_array() == 6);

constexpr int sum_span() {
  int s = 0;
  template for (constexpr int x : squares)
    s += sizeof(char[x]);
  return s;
}
static_assert(sum_span() == 30);

constexpr int sum_iota() {
  static constexpr Iota r{3, 7};
  int s = 0;
  template for (constexpr int x : r)
    s += Tag<x>::value;
  return s;
}
static_assert(sum_iota() == 3 + 4 + 5 + 6);

constexpr int empty_range() {
  static constexpr Iota r{5, 5};
  int n = 0;
  template for (constexpr int x : r)
    n += x;
  return n;
}
static_assert(empty_range() == 0);

// Dependent ranges: the size is computed at instantiation.
template <size_t N> constexpr Array<int, N> make_iota() {
  Array<int, N> a{};
  for (size_t i = 0; i < N; ++i)
    a.data[i] = int(i);
  return a;
}

template <size_t N> constexpr int count_dependent() {
  static constexpr Array<int, N> a = make_iota<N>();
  int n = 0;
  template for (constexpr int x : a)
    n += Tag<x>::value + 1;
  return n;
}
static_assert(count_dependent<0>() == 0);
static_assert(count_dependent<4>() == 1 + 2 + 3 + 4);

template <typename R> constexpr int count_typed(const R &) {
  static constexpr R r{};
  int n = 0;
  template for (auto x : r)
    n += 1 + 0 * x;
  return n;
}
static_assert(count_typed(Array<int, 5>{}) == 5);

// Member function of a class template; nested expansions.
template <typename T> struct Holder {
  static constexpr Array<T, 2> outer{{10, 20}};
  static constexpr Array<T, 3> inner{{1, 2, 3}};
  constexpr T product_sum() const {
    T s = 0;
    template for (constexpr T a : outer)
      template for (constexpr T b : inner)
        s += a * b;
    return s;
  }
};
static_assert(Holder<int>{}.product_sum() == (10 + 20) * (1 + 2 + 3));

// Inside a generic lambda, instantiated twice.
constexpr auto sum_via_lambda = [](auto span) {
  int s = 0;
  template for (constexpr int x : squares)
    s += x * span;
  return s;
};
static_assert(sum_via_lambda(1) == 30);
static_assert(sum_via_lambda(2L) == 60);

// The element type follows the range.
constexpr Array<char, 3> letters{{'a', 'b', 'c'}};
constexpr int letters_sum() {
  int s = 0;
  template for (constexpr auto c : letters) {
    static_assert(__is_same(decltype(c), const char));
    s += c - 'a';
  }
  return s;
}
static_assert(letters_sum() == 3);
