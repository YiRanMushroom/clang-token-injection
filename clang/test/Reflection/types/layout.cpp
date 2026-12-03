//===----------------------------------------------------------------------===//
//
// Copyright 2024 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// G5 layout queries. Adapted from bloomberg/clang-p2996, branch p2996, commit
// 562409c7942, libcxx/test/std/experimental/reflection/layout.pass.cpp: the
// assertions on types, variables and data members; following the working
// draft, a reference variable has no size or alignment (the fork gives them).
// Not yet here: objects and values (reflect_object, reflect_constant: G6),
// unnamed bit-fields and base classes (members_of, bases_of: G3), data member
// descriptions (R5).

// RUN: %clang_cc1 -std=c++26 -freflection -fsyntax-only -verify -triple x86_64-linux-gnu %s -fexperimental-new-constant-interpreter

#include <meta>

using int_alias = int;

static_assert(size_of(^^int) == sizeof(int));
static_assert(size_of(^^int &) == sizeof(int *));
static_assert(size_of(^^char &&) == sizeof(char *));
static_assert(size_of(^^int_alias) == sizeof(int));
static_assert(bit_size_of(^^int) == 8 * sizeof(int));
static_assert(bit_size_of(^^int &) == 8 * sizeof(int *));
static_assert(bit_size_of(^^int_alias) == 8 * sizeof(int));
static_assert(alignment_of(^^int) == alignof(int));
static_assert(alignment_of(^^char &) == alignof(char *));
static_assert(alignment_of(^^int_alias) == alignof(int));
static_assert(size_of(^^int[7]) == 7 * sizeof(int));

long x;
static_assert(size_of(^^x) == sizeof(long));
static_assert(alignment_of(^^x) == alignof(long));

struct S1 { char mem; };
static_assert(offset_of(^^S1::mem) == std::meta::member_offset{0, 0});
static_assert(size_of(^^S1::mem) == 1);
static_assert(bit_size_of(^^S1::mem) == 8);
static_assert(size_of(^^S1) == 1);

struct BitField {
  char bf1 : 1;
  char bf2 : 2;
  char : 0;
  char bf3 : 3;
  int bf4 : 3;
};
static_assert(offset_of(^^BitField::bf1) == std::meta::member_offset{0, 0});
static_assert(offset_of(^^BitField::bf2) == std::meta::member_offset{0, 1});
static_assert(offset_of(^^BitField::bf3) == std::meta::member_offset{1, 0});
static_assert(offset_of(^^BitField::bf4) == std::meta::member_offset{1, 3});
static_assert(offset_of(^^BitField::bf4).total_bits() == 11);
static_assert(bit_size_of(^^BitField::bf1) == 1);
static_assert(bit_size_of(^^BitField::bf2) == 2);
static_assert(bit_size_of(^^BitField::bf3) == 3);
static_assert(bit_size_of(^^BitField::bf4) == 3);
static_assert(size_of(^^BitField) == 4);

alignas(64) int i1;
static_assert(alignment_of(^^i1) == 64);

struct Align {
  alignas(1) char a1;
  alignas(2) char a2;
  alignas(4) char a4;
  alignas(8) char a8;

  alignas(16) int &r1;
  int &r2;
};
static_assert(alignment_of(^^Align::a1) == 1);
static_assert(alignment_of(^^Align::a2) == 2);
static_assert(alignment_of(^^Align::a4) == 4);
static_assert(alignment_of(^^Align::a8) == 8);
static_assert(alignment_of(^^Align::r1) == 16);
static_assert(alignment_of(^^Align::r2) == 8);
static_assert(size_of(^^Align::r2) == sizeof(int *));
static_assert(alignment_of(^^Align) == 16);
static_assert(offset_of(^^Align::a1) == std::meta::member_offset{0, 0});
static_assert(offset_of(^^Align::a2) == std::meta::member_offset{2, 0});
static_assert(offset_of(^^Align::a4) == std::meta::member_offset{4, 0});
static_assert(offset_of(^^Align::a8) == std::meta::member_offset{8, 0});
static_assert(offset_of(^^Align::r1) == std::meta::member_offset{16, 0});
static_assert(size_of(^^Align::a1) == sizeof(char));
static_assert(size_of(^^Align::a8) == sizeof(char));
static_assert(size_of(^^Align) == 32);

struct alignas(64) AlignedTo64 { int mem; };
static_assert(alignment_of(^^AlignedTo64) == 64);
static_assert(size_of(^^AlignedTo64) == 64);
static_assert(size_of(^^AlignedTo64::mem) == sizeof(int));

// A class template specialization is instantiated.
template <class T> struct Box { T a, b; };
static_assert(size_of(^^Box<short>) == 2 * sizeof(short));
static_assert(offset_of(^^Box<long>::b) == std::meta::member_offset{8, 0});

// Not constant.
int xi;
int &r = xi;
void fn();
struct Incomplete;
static_assert(size_of(^^r) == 8); // expected-error {{not an integral constant expression}}
// expected-note@*:* {{cannot query the size of a variable of reference type}}
static_assert(alignment_of(^^r) == 8); // expected-error {{not an integral constant expression}}
// expected-note@*:* {{cannot query the alignment of a variable of reference type}}
static_assert(size_of(^^BitField::bf1) == 1); // expected-error {{not an integral constant expression}}
// expected-note@*:* {{cannot query the size of a bit-field}}
static_assert(alignment_of(^^BitField::bf1) == 1); // expected-error {{not an integral constant expression}}
// expected-note@*:* {{cannot query the alignment of a bit-field}}
static_assert(size_of(^^fn) == 1); // expected-error {{not an integral constant expression}}
// expected-note@*:* {{cannot query the size of a function}}
static_assert(size_of(^^void()) == 1); // expected-error {{not an integral constant expression}}
// expected-note@*:* {{cannot query the size of a function type}}
static_assert(size_of(^^void) == 1); // expected-error {{not an integral constant expression}}
// expected-note@*:* {{cannot introspect the size of an incomplete type}}
static_assert(alignment_of(^^Incomplete) == 1); // expected-error {{not an integral constant expression}}
// expected-note@*:* {{cannot introspect the alignment of an incomplete type}}
static_assert(offset_of(^^x).bytes == 0); // expected-error {{not an integral constant expression}}
// expected-note@*:* {{expected a reflection of a non-static data member, unnamed bit-field or direct base class relationship}}

struct BeingDefined {
  int a;
  static_assert(offset_of(^^a).bytes == 0); // expected-error {{not an integral constant expression}}
  // expected-note@*:* {{cannot introspect the members of an incomplete type}}
};
// expected-note@*:* 0+ {{in call to}}
