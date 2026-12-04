//===--- wire.hpp - Wire types of the example -----------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Wire types shared by the compile-time code (wire.cpp) and the macro
// library (wire_native.cpp, which defines TOKEN_INJECTION_RUNTIME first):
// one header, so both sides compile the same to_wire, from_wire and
// wire_check (TIN_WIRE). The cases after the GCC implementation's example.
//
//===----------------------------------------------------------------------===//

#ifndef EXAMPLE_WIRE_HPP
#define EXAMPLE_WIRE_HPP

#include <gtl/wire>

namespace geo3 {
struct tag {
  int id;
  std::string label;
  TIN_WIRE((geo3, tag), id, label)
};

struct shape {
  std::string name;
  int n;
  gtl::native::wire::info type;
  std::vector<int> v;
  tag t;
  std::vector<tag> tags;
  double w;
  bool ok;
  unsigned u;
  TIN_WIRE((geo3, shape), name, n, type, v, t, tags, w, ok, u)
};

// For the error tests the two sides see different definitions.
#ifdef TOKEN_INJECTION_RUNTIME
// Another member type: another check value.
struct skew {
  int a;
  long c;
  TIN_WIRE((geo3, skew), a, c)
};
// Unchecked (wire_check 0), one element fewer.
struct few {
  int a;
  static constexpr const char *wire_name = "few";
  static constexpr unsigned long long wire_check = 0;
  std::tuple<int> to_wire() const { return {a}; }
  static few from_wire(int a) { return {a}; }
};
// Unchecked, the first element is a string.
struct kinded {
  std::string a;
  int b;
  static constexpr const char *wire_name = "kinded";
  static constexpr unsigned long long wire_check = 0;
  std::tuple<std::string, int> to_wire() const { return {a, b}; }
  static kinded from_wire(std::string a, int b) { return {a, b}; }
};
#else
struct skew {
  int a;
  int b;
  TIN_WIRE((geo3, skew), a, b)
};
struct few {
  int a;
  int b;
  static constexpr unsigned long long wire_check = 0;
  constexpr std::tuple<int, int> to_wire() const { return {a, b}; }
  static constexpr few from_wire(int a, int b) { return {a, b}; }
};
struct kinded {
  int a;
  int b;
  static constexpr unsigned long long wire_check = 0;
  constexpr std::tuple<int, int> to_wire() const { return {a, b}; }
  static constexpr kinded from_wire(int a, int b) { return {a, b}; }
};
#endif
} // namespace geo3

#endif // EXAMPLE_WIRE_HPP
