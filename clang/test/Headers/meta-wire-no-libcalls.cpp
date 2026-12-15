// recon/spec/behavior.md 4.2: the wire code of native code needs no
// compiler-rt builtin. A floating value <-> unsigned __int128 conversion is a
// call (__fixunssfti, __floatuntidf, ...) that an MSVC native link does not
// have (t226): wire.h converts through 64-bit halves. x86_64 lowers these
// conversions to the same calls on every system, so the default target shows
// them.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -O1 -S %s -o - | FileCheck %s
// CHECK-NOT: __{{fix|float}}{{[a-z]+}}ti
// CHECK: _Z10round_tripIdET_S0_

#include <meta>

template <class T> T round_trip(T v) {
  std::meta::wire_data d(v);
  return d.as<T>();
}
template float round_trip(float);
template double round_trip(double);
template long double round_trip(long double);
template _Float16 round_trip(_Float16);
template __bf16 round_trip(__bf16);
#ifdef __SIZEOF_FLOAT128__
template __float128 round_trip(__float128);
#endif
