// Converted from gcc/testsuite/g++.dg/token-injection/bracketless-coroutine.C by dg2lit.py
// REQUIRES: cxx-stdlib-run
// RUN: %clangxx %{cxx-stdlib-run} -std=c++26 -freflection -ftoken-injection -fproc-macro -Wno-pedantic %s -o %t
// RUN: %t
// Rust-style `result.await!.unwrap_or_co_return!()` in a coroutine.
// `await` has to parenthesize its expansion: with `co_await (\(receiver))`
// the receiver of the following call would be `(result)` only.
#include <meta>
#include <coroutine>
#include <optional>

using seq = std::meta::token_sequence;

// A minimal eager task of optional<T>.
template <class T> struct task {
  struct promise_type {
    std::optional<T> value;
    task get_return_object() { return task{std::coroutine_handle<promise_type>::from_promise(*this)}; }
    std::suspend_never initial_suspend() noexcept { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; }
    void return_value(std::optional<T> v) { value = v; }
    void unhandled_exception() { __builtin_abort(); }
  };
  std::coroutine_handle<promise_type> h;
  explicit task(std::coroutine_handle<promise_type> h) : h(h) {}
  task(task&& o) : h(o.h) { o.h = nullptr; }
  ~task() { if (h) h.destroy(); }
  // Awaiting a finished task gives its optional result.
  bool await_ready() const noexcept { return true; }
  void await_suspend(std::coroutine_handle<>) const noexcept {}
  std::optional<T> await_resume() const { return h.promise().value; }
  std::optional<T> get() const { return h.promise().value; }
};

// expr.await!  is  (co_await (expr)).
consteval seq await(seq receiver, seq) { return ^^{ (co_await (\(receiver))) }; } consteval await!(this auto&&, ...) = await;
// expr.unwrap_or_co_return!()  gives the value or leaves the coroutine
// with nullopt.  A macro cannot know whether it is in a coroutine, so
// there are two: this one and unwrap_or_return (bracketless-early-return.C).
consteval seq unwrap_or_co_return(seq receiver, seq) {
  return ^^{ ({ auto&& t_ = \(receiver); if (!t_) co_return std::nullopt; *t_; }) };
} consteval unwrap_or_co_return!(this auto&&, ...) = unwrap_or_co_return;

task<int> half(int i) {
  if (i % 2) co_return std::nullopt;
  co_return i / 2;
}

task<int> quarter(int i) {
  auto result = half(i);
  auto r = result.await!.unwrap_or_co_return!();
  auto q = half(r).await!.unwrap_or_co_return!;
  co_return q;
}

int main() {
  if (quarter(8).get() != 2) __builtin_abort();
  if (quarter(6).get()) __builtin_abort();
  if (quarter(3).get()) __builtin_abort();
}
