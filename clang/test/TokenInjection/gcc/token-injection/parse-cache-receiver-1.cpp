// Converted from gcc/testsuite/g++.dg/token-injection/parse-cache-receiver-1.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro %s -o %t
// RUN: %t
// Parse cache: the receiver of a macro call has been parsed before the
// macro is evaluated.  Where the expansion has the receiver's tokens whole,
// the parsed expression is used: the receiver means what it meant at the
// call.

#include <meta>
#include <string_view>

using seq = std::meta::token_sequence;

struct counter {
  int n = 0;
  int next() { return ++n; }
  int m = 7;
};

// Used once.
consteval seq once(seq receiver, seq) { return ^^{ (\(receiver) + 100) }; } consteval once!(this auto&&, ...) = once;
// Used twice: evaluated twice, like pasted text.
consteval seq twice(seq receiver, seq) { return ^^{ (\(receiver) * 10 + \(receiver)) }; } consteval twice!(this auto&&, ...) = twice;
// Also the second occurrence is one operand.
consteval seq cube(seq receiver, seq) { return ^^{ \(receiver) * \(receiver) * \(receiver) }; } consteval cube!(this auto&&, ...) = cube;
// Inside a lambda in the expansion: the tokens are parsed again there, so
// the lambda captures what they name.
consteval seq in_lambda(seq receiver, seq) { return ^^{ [=] { return \(receiver); } }; } consteval in_lambda!(this auto&&, ...) = in_lambda;
consteval seq in_lambda_ref(seq receiver, seq) { return ^^{ [&] { return \(receiver); }() }; } consteval in_lambda_ref!(this auto&&, ...) = in_lambda_ref;
// The expansion declares a name the receiver uses: the receiver was parsed
// at the call and keeps its meaning.
consteval seq shadow(seq receiver, seq args) {
  return ^^{ { int x = 1000; \(args) = \(receiver); } };
} consteval shadow!(this auto&&, ...) = shadow;
// The same receiver rebuilt from pieces is the same tokens.
consteval seq rebuilt(seq receiver, seq) {
  seq r;
  for (std::size_t i = 0; i < receiver.size(); ++i)
    r += receiver.subseq(i, 1);
  return ^^{ (\(r) + 1) };
} consteval rebuilt!(this auto&&, ...) = rebuilt;
// Sliced: ordinary tokens.
consteval seq first_only(seq receiver, seq) { return ^^{ (\(receiver.subseq(0, 1)) + 1) }; } consteval first_only!(this auto&&, ...) = first_only;
// Not an expression of its own.
consteval seq member(seq receiver, seq args) { return ^^{ \(args).\(receiver.subseq(2)) }; } consteval member!(this auto&&, ...) = member;
consteval seq is_ref(seq receiver, seq) { return ^^{ __is_reference(decltype(\(receiver))) }; } consteval is_ref!(this auto&&, ...) = is_ref;
consteval seq size_of(seq receiver, seq) { return ^^{ sizeof(\(receiver)) }; } consteval size_of!(this auto&&, ...) = size_of;
// The receiver is still a token sequence.
consteval seq text(seq receiver, seq) {
  return ^^{ \(std::meta::str_lit(std::meta::display_string_of(receiver))) };
} consteval text!(this auto&&, ...) = text;
consteval seq count(seq receiver, seq) { return ^^{ \(std::meta::reflect_constant(receiver.size())) }; } consteval count!(this auto&&, ...) = count;

template <class T>
int in_template(T t, int k) {
  // A dependent receiver.
  int a = t.next().once!();
  // A receiver that is not dependent.
  int b = (k + 1).once!();
  return a * 1000 + b;
}

int main() {
  counter c;
  if (c.next().once!() != 101 or c.n != 1) __builtin_abort();
  if (c.next().twice!() != 23 or c.n != 3) __builtin_abort();

  int two = 2;
  if ((two + 1).cube!() != 27) __builtin_abort();

  int v = 5;
  auto f = (v + 1).in_lambda!();
  v = 50;
  if (f() != 6) __builtin_abort();
  if ((v + 1).in_lambda_ref!() != 51) __builtin_abort();

  int x = 4, r = 0;
  (x + 1).shadow!(r);
  if (r != 5) __builtin_abort();

  if (c.next().rebuilt!() != 5 or c.n != 4) __builtin_abort();
  if (x.first_only!() != 5) __builtin_abort();

  counter d;
  if (c.m.member!(d) != 7) __builtin_abort();
  static_assert(!c.m.is_ref!());
  static_assert(c.next().size_of!() == sizeof(int));
  if (c.n != 4) __builtin_abort();

  if (std::string_view(c.next().text!()) != "c.next()") __builtin_abort();
  static_assert(c.next().count!() == 5);

  // A chain: each stage's receiver is everything before its dot.
  counter e;
  if (e.next().once!().once!().once!() != 301 or e.n != 1) __builtin_abort();
  if (e.next().twice!().once!() != 123 or e.n != 3) __builtin_abort();

  if (in_template(counter{}, 2) != 101 * 1000 + 103) __builtin_abort();
}
