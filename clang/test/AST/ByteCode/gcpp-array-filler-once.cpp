// RUN: %clang_cc1 -std=c++20 -fexperimental-new-constant-interpreter -verify %s
// RUN: %clang_cc1 -std=c++20 -fno-experimental-new-constant-interpreter -verify %s
// RUN: %clang_cc1 -std=c++20 -fexperimental-new-constant-interpreter -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++20 -fexperimental-new-constant-interpreter -ast-print %s | FileCheck %s --check-prefix=PRINT
// RUN: %clang_cc1 -std=c++20 -fno-experimental-new-constant-interpreter -ast-print %s | FileCheck %s --check-prefix=PRINT
// expected-no-diagnostics

// The array filler of a primitive array is evaluated once and stored into
// every remaining element (InitElems), and the value of the array keeps its
// trailing zeros as a filler: a large zero-filled array costs no evaluation
// and no value per element (FIX-BC-ARRAY-FILLER).
// The value has the shape the other evaluator gives it, the filler where the
// initializer stops naming elements, so that it prints the same with both
// (PRINT; SemaTemplate/temp_arg_string_printing.cpp).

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

// The shape of the value: the template arguments print the same with both
// evaluators.
template <class T, T... I> struct seq {};
struct C8 {
  char v[8];
  constexpr C8(const char (&s)[8]) : C8(s, __make_integer_seq<seq, int, 8>()) {}
  constexpr C8(const char *s, int n) : v{} {
    for (int i = 0; i != n; ++i)
      v[i] = s[i];
  }
  template <int... I>
  constexpr C8(const char (&s)[8], seq<int, I...>) : v{s[I]...} {}
};
struct S8 { char v[8]; };
struct I4 { int v[4]; };
struct D3 { double v[3]; };
template <auto> struct P {};
constexpr I4 written() {
  I4 x{};
  x.v[2] = 5;
  return x;
}
P<C8("escape\0")> named_all;
P<C8("ab", 2)> written_chars;
P<S8{"escape\0"}> literal_nul;
P<S8{"ab"}> literal_short;
P<S8{"abcdefg"}> literal_full;
P<I4{{1}}> one;
P<I4{{1, 0, 0}}> zeros_named;
P<I4{}> none;
P<written()> after_zero;
P<D3{{1.5}}> dbl;
struct I16 { int v[16]; };
constexpr I16 grown(int n) {
  I16 x = {{1}};
  for (int i = 0; i != n; ++i)
    x.v[i] = 2;
  return x;
}
constexpr I16 copied() {
  I16 x = {{3}};
  I16 y = x;
  return y;
}
P<grown(1)> grown_1;
P<grown(9)> grown_9;
P<copied()> copied_1;
// PRINT{LITERAL}: template<> struct P<C8{{101, 115, 99, 97, 112, 101, 0, 0}}> {
// PRINT{LITERAL}: template<> struct P<C8{{97, 98, 0, 0, 0, 0, 0, 0}}> {
// PRINT{LITERAL}: template<> struct P<S8{"escape"}> {
// PRINT{LITERAL}: template<> struct P<S8{{97, 98}}> {
// PRINT{LITERAL}: template<> struct P<S8{{97, 98, 99, 100, 101, 102, 103}}> {
// PRINT{LITERAL}: template<> struct P<I4{{1}}> {
// PRINT{LITERAL}: template<> struct P<I4{{}}> {
// PRINT{LITERAL}: template<> struct P<I4{{0, 0, 5, 0}}> {
// PRINT{LITERAL}: template<> struct P<D3{{1.500000e+00}}> {
// PRINT{LITERAL}: template<> struct P<I16{{2}}> {
// PRINT{LITERAL}: template<> struct P<I16{{2, 2, 2, 2, 2, 2, 2, 2, 2, 0, 0, 0, 0, 0, 0, 0}}> {
// PRINT{LITERAL}: template<> struct P<I16{{3}}> {
