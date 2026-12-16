// The char_traits fast path (InterpStdCall.cpp) writes as the function it
// takes the place of: std::char_traits<C> assigns, so the characters must be
// alive; libstdc++'s __gnu_cxx::char_traits<C> constructs them
// (std::construct_at). Once, every std::char_traits constructed when the
// translation unit had a namespace __gnu_cxx, even an empty one, and an
// assignment outside the characters' lifetime was accepted.

// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify=both %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify=both %s \
// RUN:   -fexperimental-new-constant-interpreter

namespace std {
using size_t = decltype(sizeof 0);
template <class T> struct allocator {
  constexpr T *allocate(size_t n) {
    return static_cast<T *>(::operator new(n * sizeof(T)));
  }
  constexpr void deallocate(T *p, size_t) { ::operator delete(p); }
};
template <class C> struct char_traits {
  static constexpr C *assign(C *s, size_t n, C a) {
    for (size_t i = 0; i != n; ++i)
      s[i] = a; // both-note {{assignment to object outside its lifetime}}
    return s;
  }
};
} // namespace std
namespace __gnu_cxx {}

consteval bool fill() {
  char *p = std::allocator<char>().allocate(4); // both-note {{heap allocation performed here}}
  std::char_traits<char>::assign(p, 4, 'a'); // both-note {{in call to}}
  bool ok = p[3] == 'a';
  std::allocator<char>().deallocate(p, 4);
  return ok;
}
static_assert(fill()); // both-error {{not an integral constant expression}} \
                       // both-note {{in call to 'fill()'}}
