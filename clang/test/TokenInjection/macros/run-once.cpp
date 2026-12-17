// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s

// Spec 0.1: a macro call runs once where it stands; every later read of it
// uses that result: the tokens it returned, what it queued at the call and
// what it skipped (2.9). A call an outer result holds twice is two calls,
// each run where it is read (P3294 f9fbac1; call-copies.cpp). An argument of a typed macro
// is read for its type before the outer macro runs, so a call in it runs
// there. The depth-30 nests take 2^30 runs when each read runs the call.

#include <meta>
using seq = std::meta::token_sequence;

// The examples of 0.1.
consteval seq peek_impl(seq, seq) {
  auto t = std::meta::token_at(std::meta::current_input());
  return t.is_empty() ? ^^{ 2.0 } : t.is(")") ? ^^{ 1 } : ^^{ 'c' };
}
consteval peek!(...) = peek_impl;
consteval seq s1(seq, seq) { return ^^{ 1 }; }
consteval seq s2(seq, seq) { return ^^{ 2 }; }
consteval seq s3(seq, seq) { return ^^{ 3 }; }
consteval show!(int) = s1;
consteval show!(double) = s2;
consteval show!(char) = s3;
consteval seq plus0(seq, seq a) { return ^^{ \(a) + 0 }; }
consteval ix!(double) = plus0;
consteval ix!(char) = plus0;
consteval wrap!(...) = plus0;
// peek! runs first, where written (an argument of the typed ix!), and sees
// the end (ix!'s `)`); ix! receives the expanded result, 2.0.
static_assert(show!(ix!(peek!())) == 2);
// wrap!(...) does not read its argument: peek! is first read in wrap!'s result
// and sees `+`.
static_assert(wrap!(peek!()) == 'c' + 0);
// twice!(idc!(3)): two calls of idc!: the second run defines counter::ran
// again.
namespace counter {}
consteval seq id_once(seq, seq a) {
  queue_injection(^^counter, ^^{ int ran = 1; }); // expected-error@47 {{redefinition of 'ran'}}
  return ^^{ (\(a)) };
}
consteval idc!(int) = id_once;
consteval seq twice_impl(seq, seq a) { return ^^{ (\(a)) * (\(a)) }; }
consteval twice!(...) = twice_impl;
static_assert(twice!(idc!(3)) == 9);

consteval seq idf(seq, seq a) { return ^^{ (\(a)) }; }
consteval id!(int) = idf;

// Calls that read the token after them, nested.
consteval seq rid_impl(seq, seq a) {
  auto t = std::meta::token_at(std::meta::current_input());
  return t.is_empty() ? ^^{ (\(a)) } : ^^{ ((\(a))) };
}
consteval rid!(int) = rid_impl;
static_assert(rid!(rid!(rid!(rid!(rid!(rid!(rid!(rid!(rid!(rid!(rid!(rid!(rid!(rid!(rid!(rid!(rid!(rid!(rid!(rid!(rid!(rid!(rid!(rid!(rid!(rid!(rid!(rid!(rid!(rid!(1)))))))))))))))))))))))))))))) == 1);

// A call that queues tokens at the call and skips the group after it.
consteval seq take_impl(seq, seq) {
  auto p = std::meta::current_input();
  auto end = std::meta::skip_group(p);
  std::meta::queue_injection(^^{ 0 + });
  std::meta::queue_resume_at(end);
  return std::meta::tokens_between(p, end);
}
consteval take!(...) = take_impl;
static_assert(id!(take!() (id!(take!() (id!(take!() (id!(take!() (id!(take!() (id!(take!() (id!(take!() (id!(take!() (id!(take!() (id!(take!() (id!(take!() (id!(take!() (id!(take!() (id!(take!() (id!(take!() (id!(take!() (id!(take!() (id!(take!() (id!(take!() (id!(take!() (id!(take!() (id!(take!() (id!(take!() (id!(take!() (id!(take!() (id!(take!() (id!(take!() (id!(take!() (id!(take!() (id!(take!() (1)))))))))))))))))))))))))))))))))))))))))))))))))))))))))))) == 1);

// locked! (2.9) in a lambda in the argument of a typed call, nested.
struct M {};
struct G { constexpr G(M &) {} };
consteval seq locked_impl(seq, seq mtx) {
  auto p = std::meta::current_input();
  if (!std::meta::token_at(p).is("{"))
    throw std::meta::exception("locked!: a block must follow", ^^locked_impl);
  auto end = std::meta::skip_group(p);
  seq body = std::meta::tokens_between(p, end);
  std::meta::queue_resume_at(end);
  return ^^{ { G _g(\(mtx)); \(body) } };
}
consteval locked!(...) = locked_impl;
static_assert(id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + id!([] { M m; int r = 0; locked!(m) { r = 1 + 0; } return r; }()); } return r; }()); } return r; }()); } return r; }()); } return r; }()); } return r; }()); } return r; }()); } return r; }()); } return r; }()); } return r; }()); } return r; }()); } return r; }()); } return r; }()); } return r; }()); } return r; }()); } return r; }()); } return r; }()); } return r; }()); } return r; }()); } return r; }()); } return r; }()); } return r; }()); } return r; }()); } return r; }()); } return r; }()); } return r; }()); } return r; }()); } return r; }()); } return r; }()); } return r; }()) == 30);

// A failing call reports at each run: twice!'s two copies are two calls; in
// a read for types the failure is reported where the call is.
consteval seq bad_impl(seq, seq) { throw std::meta::exception(u8"bad! failed", ^^bad_impl); }
consteval bad!(...) = bad_impl;
constexpr int f = twice!(bad!());    // expected-error 2 {{expansion of macro 'bad!' is not a constant expression}}
consteval only!(int) = s1;
constexpr int g = only!(bad!());     // expected-error {{expansion of macro 'bad!' is not a constant expression}} \
                                     // expected-error {{no macro 'only!' accepts the arguments}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify -Xclang -verify-ignore-unexpected=note %s
