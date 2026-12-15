// RUN: %clang_cc1 -std=c++20 -fexperimental-new-constant-interpreter -verify %s
// RUN: %clang_cc1 -std=c++20 -fno-experimental-new-constant-interpreter -verify %s
// RUN: %clang_cc1 -std=c++20 -fexperimental-new-constant-interpreter -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s
// expected-no-diagnostics

// The array filler of a primitive array is evaluated once and stored into
// every remaining element (InitElems), and the value of the array keeps its
// trailing zeros as a filler: a large zero-filled array costs no evaluation
// and no value per element (FIX-BC-ARRAY-FILLER).

constexpr int a[1000] = {1, 2};
static_assert(a[0] == 1 && a[1] == 2 && a[2] == 0 && a[999] == 0);

constexpr double d[4] = {1.5};
static_assert(d[0] == 1.5 && d[3] == 0.0);
constexpr bool b[3] = {true};
static_assert(b[0] && !b[2]);
constexpr const int *p[3] = {&a[1]};
static_assert(*p[0] == 2 && p[1] == nullptr && p[2] == nullptr);
constexpr char s[10] = "ab";
static_assert(s[1] == 'b' && s[2] == 0 && s[9] == 0);

// Zero-initialized, then written.
constexpr int local() {
  int arr[100] = {};
  arr[99] = 7;
  int z[5]{};
  z[2] = 3;
  int f[6] = {4};
  f[5] = 1;
  return arr[0] + arr[99] + z[2] + z[4] + f[0] + f[3] + f[5];
}
static_assert(local() == 7 + 3 + 4 + 1);

struct Agg { int n; int v[8]; };
constexpr Agg g = {3, {9}};
static_assert(g.n == 3 && g.v[0] == 9 && g.v[7] == 0);

// A large zero-filled global array: one value and a filler.
unsigned char big[16u << 20] = {1};
int zeros[4u << 20] = {};
// CHECK: @big = global <{ i8, [16777215 x i8] }> <{ i8 1, [16777215 x i8] zeroinitializer }>
// CHECK: @zeros = global [4194304 x i32] zeroinitializer
