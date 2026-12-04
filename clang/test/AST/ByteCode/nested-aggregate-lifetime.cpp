// RUN: %clang_cc1 -std=c++20 -fexperimental-new-constant-interpreter -verify=expected,both %s
// RUN: %clang_cc1 -std=c++20 -verify=ref,both %s

// both-no-diagnostics

// An aggregate member initialized from a nested init list is under
// construction while its own initializers run, like `this` in a constructor:
// placement new into one of its subobjects (here a small-string buffer, as
// in libstdc++'s std::string) must see its lifetime as started.

namespace std {
using size_t = decltype(sizeof(0));
template <class T, class... A> constexpr T *construct_at(T *p, A &&...a) {
  return ::new ((void *)p) T(static_cast<A &&>(a)...);
}
} // namespace std
void *operator new(std::size_t, void *p) noexcept { return p; }

struct str {
  union { char buf[4]; long cap; };
  constexpr str(const char *c) {
    for (int i = 0; i < 4; ++i)
      buf[i] = 0;
    std::construct_at(&buf[0], c[0]);
  }
  constexpr char first() const { return buf[0]; }
};

struct inner { int a; str s; };
struct shape { str name; inner in; };
struct shape2 { inner in; };
struct shape3 { inner arr[2]; };
struct derived : inner { int z; };
union U { int i; inner in; constexpr ~U() {} };

constexpr bool nested() { shape s{"box", {7, "seven"}}; return s.in.s.first() == 's'; }
static_assert(nested());
constexpr bool onlyMember() { shape2 s{{7, "seven"}}; return s.in.s.first() == 's'; }
static_assert(onlyMember());
constexpr bool arrayMember() {
  shape3 s{{{7, "seven"}, {8, "eight"}}};
  return s.arr[0].s.first() == 's' && s.arr[1].s.first() == 'e';
}
static_assert(arrayMember());

// These already worked; keep them working.
constexpr bool topLevel() { inner i{7, "seven"}; return i.s.first() == 's'; }
static_assert(topLevel());
constexpr bool explicitTemp() { shape s{"box", inner{7, "seven"}}; return s.in.s.first() == 's'; }
static_assert(explicitTemp());
constexpr bool base() { derived d{{7, "seven"}, 1}; return d.s.first() == 's'; }
static_assert(base());
constexpr bool unionMember() { U u{.in = {7, "seven"}}; return u.in.s.first() == 's'; }
static_assert(unionMember());

constexpr shape global{"box", {7, "seven"}};
static_assert(global.in.s.first() == 's');
