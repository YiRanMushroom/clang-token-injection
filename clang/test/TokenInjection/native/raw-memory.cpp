// recon/spec/behavior.md 4.2, 17.6: every fundamental type and the class
// shapes, round-tripped through raw memory (store, load), the wire (to, from,
// its bytes) and a vector of it; then one value of each, in one class, through
// a native call that returns it (one call: each native function compiles once).
// - the arithmetic types are the compiler's, whatever the library and the
//   language mode say (__int128 outside GNU modes, _Float16, __bf16,
//   __float128, _BitInt);
// - an integer crosses whole, of any width (_BitInt(256) near its limits);
// - a floating value crosses in its own type: exactly, with its sign, its
//   infinities, NaN and denormal values;
// - as<T> takes any value T holds exactly, whatever type it was made from;
// - raw memory keeps the bits of _Float16 and __bf16, and a bit-precise
//   integer's padding bits are not part of its value.

// REQUIRES: cxx-stdlib, plugins
// RUN: rm -rf %t && split-file %s %t && cd %t && mkdir gnu
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile nat.cppm -o nat.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c nat.pcm -o nat.o
// RUN: %clangxx %{cxx-stdlib} -shared nat.o -o libnat%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=nat.pcm -fnative-macro-lib=./libnat%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
// In a GNU mode the library's traits count __int128 as arithmetic.
// RUN: %clang %{cxx-stdlib} -std=gnu++26 -freflection -ftoken-injection -fdecorators \
// RUN:   --precompile nat.cppm -o gnu/nat.pcm
// RUN: %clang %{cxx-stdlib} -std=gnu++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fPIC -c gnu/nat.pcm -o gnu/nat.o
// RUN: %clangxx %{cxx-stdlib} -shared gnu/nat.o -o gnu/libnat%pluginext
// RUN: %clang %{cxx-stdlib} -std=gnu++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fnative-module-file=gnu/nat.pcm -fnative-macro-lib=./gnu/libnat%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp

//--- shapes.h
// The class shapes, in the program and exported by the native module.
namespace shapes {
@std::meta::wire struct bits {
  unsigned a : 3;
  int b : 5;
  bool c : 1;
  unsigned long long d : 40;
  char e;
  constexpr bool operator==(const bits &) const = default;
};
@std::meta::wire struct padded {
  char c;
  double d;
  short s;
  long double ld;
  __int128 i;
  _Float16 h;
  constexpr bool operator==(const padded &o) const {
    return c == o.c && d == o.d && s == o.s && ld == o.ld && i == o.i &&
           h == o.h;
  }
};
struct base {
  int x;
  char c;
  float f;
  constexpr bool operator==(const base &) const = default;
};
@std::meta::wire struct derived : base {
  constexpr bool operator==(const derived &) const = default;
};
enum class e8 : unsigned char { a = 200 };
enum e128 : __int128 { big = (__int128)1 << 120 };
// One member of each type.
@std::meta::wire struct all {
  bool b;
  char c;
  signed char sc;
  unsigned char uc;
  wchar_t wc;
  char8_t c8;
  char16_t c16;
  char32_t c32;
  short s;
  unsigned short us;
  int i;
  unsigned u;
  long l;
  unsigned long ul;
  long long ll;
  unsigned long long ull;
  __int128 i128;
  unsigned __int128 u128;
  _BitInt(37) b37;
  unsigned _BitInt(100) b100;
  _BitInt(256) b256;
  unsigned _BitInt(300) b300;
  float f;
  double d;
  long double ld;
  _Float16 f16;
  __bf16 bf16;
#ifdef __SIZEOF_FLOAT128__
  __float128 f128;
#endif
  e8 en8;
  e128 en128;
  bits bf;
  padded pd;
  derived dv;
};
} // namespace shapes

//--- nat.cppm
module;
#include <meta>
export module nat;
export {
#include "shapes.h"
}
export namespace nat {
@std::meta::native_consteval_implementation shapes::all echo(shapes::all v) {
  return v;
}
} // namespace nat

//--- main.cpp
// expected-no-diagnostics
#include <meta>
#include "shapes.h"
#include <limits>
#include <string>
#include <vector>
namespace nat {
@std::meta::native_consteval consteval shapes::all echo(shapes::all);
}
namespace raw = std::meta::raw;
using std::meta::wire;
using std::meta::wire_data;

// Equal, for a floating value bit for bit: NaN and the sign of zero.
template <class T> constexpr bool same(T a, T b) {
  if constexpr (__is_floating_point(T))
    return (a != a && b != b) ||
           (a == b && __builtin_signbit(a) == __builtin_signbit(b));
  else
    return a == b;
}

template <class T> consteval bool round_trips(T v) {
  raw::address p = raw::alloc(sizeof(T));
  raw::set(p, 0xa5, sizeof(T)); // padding is not part of the value
  raw::store(p, v);
  bool ok = same(raw::load<T>(p), v);
  raw::free(p);
  std::string s;
  wire<T>::to(v).__serialize(s);
  const char *b = s.data();
  ok = ok && same(wire<T>::from(wire_data::__parse(b, s.data() + s.size())), v) &&
       b == s.data() + s.size();
  std::vector<T> l = wire<std::vector<T>>::from(wire<std::vector<T>>::to({v, v}));
  return ok && l.size() == 2 && same<T>(l[1], v);
}
template <class T, class... Ts> consteval bool row(Ts... vs) {
  return (round_trips(static_cast<T>(vs)) && ...);
}

template <class T> using L = std::numeric_limits<T>;
using i256 = _BitInt(256);
using u300 = unsigned _BitInt(300);
constexpr i256 max256 = i256(~(unsigned _BitInt(256))0 >> 1);
static_assert(row<bool>(false, true));
static_assert(row<char>('a', -1, 127));
static_assert(row<signed char>(-128, 127));
static_assert(row<unsigned char>(0, 255));
static_assert(row<wchar_t>(L'x', -1));
static_assert(row<char8_t>(u8'x', 255));
static_assert(row<char16_t>(u'x', 0xffff));
static_assert(row<char32_t>(U'x', 0x10ffff));
static_assert(row<short>(-32768, 32767));
static_assert(row<unsigned short>(0, 65535));
static_assert(row<int>(L<int>::min(), L<int>::max()));
static_assert(row<unsigned>(0, ~0u));
static_assert(row<long>(L<long>::min(), L<long>::max()));
static_assert(row<unsigned long>(0, ~0ul));
static_assert(row<long long>(L<long long>::min(), 1));
static_assert(row<unsigned long long>(~0ull, 1ull << 63));
static_assert(row<__int128>(-((__int128)1 << 127), ((__int128)1 << 100) + 5, -1));
static_assert(row<unsigned __int128>(~(unsigned __int128)0, (unsigned __int128)1 << 64));
static_assert(row<_BitInt(37)>(-5, (1LL << 36) - 1, -(1LL << 36)));
static_assert(row<unsigned _BitInt(100)>(~(unsigned _BitInt(100))0, 1));
static_assert(row<i256>(max256, max256 - 1, -max256, -max256 - 1, i256(1) << 200,
                        -(i256(1) << 130) + 1, 5, -5));
static_assert(row<u300>(~u300(0), ~u300(0) - 7, u300(1) << 299, 1));
static_assert(row<_BitInt(129)>(_BitInt(129)(1) << 128, ~(_BitInt(129)(1) << 128)));
static_assert(row<float>(0.1f, -L<float>::denorm_min(), L<float>::max(), -0.0f,
                         L<float>::infinity(), L<float>::quiet_NaN()));
static_assert(row<double>(0.1, L<double>::denorm_min(), -L<double>::max(), -0.0,
                          -L<double>::infinity(), L<double>::quiet_NaN()));
static_assert(row<long double>(0.1L, L<long double>::denorm_min(),
                               L<long double>::max(), -0.0L));
static_assert(row<_Float16>((_Float16)0.1, (_Float16)65504, (_Float16)-0x1p-24,
                            -0.0));
static_assert(row<__bf16>((__bf16)0.1, (__bf16)-0x1p-133, (__bf16)0x1p127));
#ifdef __SIZEOF_FLOAT128__
static_assert(row<__float128>((__float128)1 / 3, -(__float128)1e-4940L,
                              (__float128)L<long double>::max() * 2));
#endif
static_assert(row<shapes::e8>(shapes::e8::a) && row<shapes::e128>(shapes::big));

// The class shapes: bit-fields, padding, long double, __int128, a base.
static_assert(round_trips(shapes::bits{5, -9, true, (1ull << 39) + 3, 'z'}));
static_assert(round_trips(shapes::padded{'a', 0.1, -2, 0.1L,
                                         -((__int128)1 << 100), (_Float16)1.5}));
static_assert(round_trips(shapes::derived{{7, 'q', -0.f}}));

// Through the native call: the compiler writes each member and reads it back.
consteval bool all_same(const shapes::all &a, const shapes::all &b) {
  constexpr auto ctx = std::meta::access_context::unchecked();
  bool ok = true;
  template for (constexpr auto m : std::define_static_array(
                    std::meta::nonstatic_data_members_of(^^shapes::all, ctx)))
    ok = ok && same(a.[:m:], b.[:m:]);
  return ok;
}
constexpr shapes::all one = {
    true, -1, -128, 255, L'x', u8'x', 0xffff, 0x10ffff, -32768, 65535,
    L<int>::min(), ~0u, L<long>::min(), ~0ul, L<long long>::min(), ~0ull,
    -((__int128)1 << 127), ~(unsigned __int128)0, -(1LL << 36),
    ~(unsigned _BitInt(100))0, -max256 - 1, ~u300(0) - 7,
    -L<float>::denorm_min(), 0.1,
    L<long double>::denorm_min(), (_Float16)-0x1p-24, (__bf16)0x1p127,
#ifdef __SIZEOF_FLOAT128__
    (__float128)1 / 3,
#endif
    shapes::e8::a, shapes::big, {5, -9, true, (1ull << 39) + 3, 'z'},
    {'a', 0.1, -2, 0.1L, -((__int128)1 << 100), (_Float16)1.5}, {{7, 'q', -0.f}}};
static_assert(all_same(nat::echo(one), one));
static_assert([] {
  shapes::all x = one;
  x.d = L<double>::quiet_NaN();
  x.f = -0.0f;
  x.ld = -L<long double>::infinity();
  return all_same(nat::echo(x), x);
}());

// as<T>: any value T holds exactly, whatever type it was made from.
constexpr bool bad(auto f) {
  try {
    f();
  } catch (const std::meta::bad_wire &) {
    return true;
  }
  return false;
}
static_assert(wire_data((__int128)1 << 100).as<double>() == 0x1p100);
static_assert(wire_data(0x1p100).as<unsigned __int128>() == (unsigned __int128)1 << 100);
static_assert(wire_data(0.5).as<_Float16>() == (_Float16)0.5);
static_assert(wire_data((_Float16)0.1).as<double>() == (double)(_Float16)0.1);
static_assert(wire_data(-(__int128)1 << 127).as<__int128>() == -(__int128)1 << 127);
static_assert(wire_data(3.0).as<char>() == 3 && wire_data(1.0).as<bool>());
static_assert(bad([] { return wire_data((__int128)1 << 100).as<long long>(); }));
static_assert(bad([] { return wire_data(((__int128)1 << 100) + 1).as<double>(); }));
static_assert(bad([] { return wire_data((unsigned __int128)1 << 127).as<__int128>(); }));
static_assert(bad([] { return wire_data(-1).as<unsigned __int128>(); }));
// Wider than 128 bits: a value of another type in a _BitInt, a power of two
// in a floating type, nothing T does not hold.
static_assert(wire_data(i256(1) << 200).as<double>() == 0x1p200);
static_assert(wire_data(0x1p200).as<i256>() == i256(1) << 200);
static_assert(wire_data(-(__int128)1 << 127).as<i256>() == -(i256(1) << 127));
static_assert(wire_data(max256).as<u300>() == u300(max256));
static_assert(wire_data(~u300(0) >> 45).as<unsigned _BitInt(255)>() ==
              ~(unsigned _BitInt(255))0);
static_assert(bad([] { return wire_data((i256(1) << 200) + 1).as<double>(); }));
static_assert(bad([] { return wire_data(i256(1) << 200).as<unsigned __int128>(); }));
static_assert(bad([] { return wire_data(max256).as<long long>(); }));
static_assert(bad([] { return wire_data(-max256).as<u300>(); }));
static_assert(bad([] { return wire_data(~u300(0)).as<i256>(); }));
static_assert(bad([] { return wire_data(u300(max256) + 1).as<i256>(); }));
static_assert(bad([] { return wire_data(0.1).as<_Float16>(); }));
static_assert(bad([] { return wire_data(70000.0).as<_Float16>(); }));
static_assert(bad([] { return wire_data((_BitInt(37))(1LL << 35)).as<_BitInt(36)>(); }));
static_assert(bad([] { return wire_data(L<double>::infinity()).as<long long>(); }));
static_assert(bad([] { return wire_data(2.5).as<int>(); }));
static_assert(bad([] { return wire_data(2.0).as<bool>(); }));
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: rm -rf %t && split-file %s %t && cd %t && mkdir gnu
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile nat.cppm -o nat.pcm
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c nat.pcm -o nat.o
// RUN: %clangxx %{cxx-stdlib} -shared nat.o -o libnat%pluginext
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-module-file=nat.pcm -fnative-macro-lib=./libnat%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
// RUN: %clang %{cxx-stdlib} -std=gnu++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   --precompile nat.cppm -o gnu/nat.pcm
// RUN: %clang %{cxx-stdlib} -std=gnu++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fPIC -c gnu/nat.pcm -o gnu/nat.o
// RUN: %clangxx %{cxx-stdlib} -shared gnu/nat.o -o gnu/libnat%pluginext
// RUN: %clang %{cxx-stdlib} -std=gnu++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fnative-module-file=gnu/nat.pcm -fnative-macro-lib=./gnu/libnat%pluginext \
// RUN:   -fnative-cache-path=%t/cache -fsyntax-only -Xclang -verify main.cpp
