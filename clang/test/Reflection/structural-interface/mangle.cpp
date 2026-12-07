// RUN: %clang_cc1 -std=c++26 -freflection -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s --check-prefix=ITANIUM
// RUN: %clang_cc1 -std=c++26 -freflection -triple x86_64-pc-windows-msvc -emit-llvm -o - %s | FileCheck %s --check-prefix=MSVC

// Template arguments of types structural by their structural_interface
// (recon/spec/behavior.md chapter 16) are mangled by the parameter object's
// value, from_structural(r): arguments with the same r have the same name.

namespace std::meta {
template <class T> struct structural_interface;
}

class Celsius {
  int tenths_;
public:
  constexpr explicit Celsius(int t) : tenths_(t) {}
  constexpr int tenths() const { return tenths_; }
};

template <>
struct std::meta::structural_interface<Celsius> {
  static constexpr int     to_structural(const Celsius &c) { return c.tenths(); }
  static constexpr Celsius from_structural(int r)          { return Celsius(r); }
};

class Frac {
  int n_, d_;
public:
  constexpr Frac(int n, int d) : n_(n), d_(d) {}
  constexpr int num() const { return n_; }
  constexpr int den() const { return d_; }
};
struct FracRep { int n, d; };
constexpr int gcd(int a, int b) { return b ? gcd(b, a % b) : a; }
template <>
struct std::meta::structural_interface<Frac> {
  static constexpr FracRep to_structural(const Frac &f) {
    int g = gcd(f.num(), f.den());
    return {f.num() / g, f.den() / g};
  }
  static constexpr Frac from_structural(FracRep r) { return Frac(r.n, r.d); }
};

template <Celsius C> int temp() { return C.tenths(); }
template <Frac F> int scale() { return F.num(); }

int use() {
  return temp<Celsius(215)>() + scale<Frac(2, 4)>() + scale<Frac(1, 2)>();
}

// ITANIUM-DAG: define linkonce_odr {{.*}} @_Z4tempIXtl7CelsiusLi215EEEEiv(
// ITANIUM-DAG: define linkonce_odr {{.*}} @_Z5scaleIXtl4FracLi1ELi2EEEEiv(
// ITANIUM-NOT: @_Z5scaleIXtl4FracLi2ELi4EEEEiv
// MSVC-DAG: define linkonce_odr {{.*}} @"??$temp@$2VCelsius@@H0NH@@@@YAHXZ"(
// MSVC-DAG: define linkonce_odr {{.*}} @"??$scale@$2VFrac@@H00H01@@@YAHXZ"(
// MSVC-NOT: @"??$scale@$2VFrac@@H01H03@@@YAHXZ"
