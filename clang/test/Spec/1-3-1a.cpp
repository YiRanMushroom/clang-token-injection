// recon/spec/behavior.md 1.3, the text_origin example: an error in tokens made
// by tokenize is reported where the text comes from, with one note at the
// tokenize call. The example's schema.json does not exist here (it need not).

// REQUIRES: cxx-stdlib
// RUN: not %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only %s 2>&1 | FileCheck %s

#include <meta>
using namespace std::meta;
constexpr std::string_view name = "Row";

struct text_origin_is_this { std::meta::text_origin o{"f", 1, 1}; };
static_assert(text_origin{}.line == 1 && text_origin{}.column == 1);

consteval { queue_injection(tokenize(text_origin{"schema.json", 12, 5}, "struct ", name, " {\n  intt id;\n};")); }
// CHECK:      schema.json:13:3: error: unknown type name 'intt'
// CHECK-NOT:  {{error|note|In file included}}
// CHECK:      1-3-1a.cpp:[[@LINE-3]]:29: note: in tokens made by tokenize here
// CHECK-NOT:  {{error|note}}
// CHECK:      1 error generated.
