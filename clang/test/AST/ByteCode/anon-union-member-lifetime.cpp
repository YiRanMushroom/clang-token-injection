// RUN: %clang_cc1 -std=c++20 -fexperimental-new-constant-interpreter -verify=expected,both %s
// RUN: %clang_cc1 -std=c++20 -verify=ref,both %s

// both-no-diagnostics

// A member of an anonymous union (or struct) initialized by a constructor's
// mem-initializer: the anonymous object is under construction while the
// member's constructor runs, so construct_at into one of the member's
// subobjects must see its lifetime as started. This is the MSVC STL's
// std::expected / std::optional holding a std::string with a long value.

namespace std {
using size_t = decltype(sizeof(0));
template <class T, class... A> constexpr T *construct_at(T *p, A &&...a) {
  return ::new ((void *)p) T(static_cast<A &&>(a)...);
}
} // namespace std
void *operator new(std::size_t, void *p) noexcept { return p; }

struct S2 {
  char *p;
  constexpr S2(char *q) : p(nullptr) { std::construct_at(&p, q); }
};
struct OB {
  union { char d; S2 v; };
  constexpr OB(char *q) : v(q) {}
  constexpr ~OB() {}
};
consteval bool b() { char c = 0; OB o(&c); return o.v.p == &c; }
static_assert(b());

// Nested: an anonymous struct inside an anonymous union.
struct OC {
  union { char d; struct { int k; S2 v; }; };
  constexpr OC(char *q) : v(q) {}
  constexpr ~OC() {}
};
consteval bool c() { char ch = 0; OC o(&ch); return o.v.p == &ch; }
static_assert(c());
