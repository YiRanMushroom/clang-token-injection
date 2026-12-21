// The char_traits fast path (InterpStdCall.cpp) leaves a range that begins
// past the end of its array to the library's definition: libc++'s
// string_view::find(c, pos) searches from data() + pos, past the end when pos
// is the size, with no characters. That pointer once failed an assertion.

// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s \
// RUN:   -fexperimental-new-constant-interpreter
// expected-no-diagnostics

namespace std {
using size_t = decltype(sizeof 0);
template <class C> struct char_traits {
  static constexpr const C *find(const C *s, size_t n, const C &a) {
    for (size_t i = 0; i != n; ++i)
      if (s[i] == a)
        return s + i;
    return nullptr;
  }
};
} // namespace std

constexpr char text[] = {'a', '\n', 'b', '\n'};

consteval int lines() {
  int n = 0;
  for (std::size_t i = 0; i <= sizeof(text); ++i)
    if (std::char_traits<char>::find(text + i, sizeof(text) - i, '\n'))
      ++n;
  return n;
}
static_assert(lines() == 4);
