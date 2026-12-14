// recon/spec/behavior.md 17: gtl::vector and gtl::string exist only during
// constant evaluation. Their values are consteval-only (they hold a
// reflection, P4101), so one in a plain function is ill-formed where it is
// declared, and a constexpr function or lambda that holds one is immediate:
// it runs as one evaluation (before, each member call was an evaluation of
// its own, and a later one used memory an earlier one had freed).
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -fsyntax-only -std=c++26 -Xclang -freflection -Xclang -verify %s

#include <gtl/string>
#include <gtl/vector>

void plain() {
  gtl::vector<int> v; // expected-error {{'v' is initialized with a consteval-only value but is not declared constexpr}} expected-note {{}}
  gtl::string s;      // expected-error {{'s' is initialized with a consteval-only value but is not declared constexpr}} expected-note {{}}
}
struct Copyable {
  int n;
  constexpr Copyable(int n) : n(n) {}
  constexpr Copyable(const Copyable &o) : n(o.n) {}
};
void plain_other() {
  gtl::vector<Copyable> v; // expected-error {{'v' is initialized with a consteval-only value but is not declared constexpr}} expected-note {{}}
}

// Immediate by escalation: each runs as one evaluation.
constexpr int sum() {
  gtl::vector<int> v{1, 2, 3};
  v.push_back(4);
  int s = 0;
  for (int x : v)
    s += x;
  return s;
}
constexpr int sizes() {
  gtl::vector<int> v(3, 1);
  gtl::string s = "ab";
  s += "cd";
  gtl::vector<Copyable> c{Copyable(1), Copyable(2)};
  return v.size() + s.size() + c.size();
}
constexpr auto in_lambda = [] {
  gtl::vector<int> v;
  v.push_back(5);
  return int(v[0]);
};
template <class T> constexpr T in_template() {
  gtl::vector<T> v{T(6)};
  return v[0];
}
int run_time() { return sum() + sizes() + in_lambda() + in_template<int>(); }
static_assert(sum() == 10 && sizes() == 9 && in_lambda() == 5 &&
              in_template<int>() == 6);

int rt();
constexpr auto needs_run_time = [] {
  gtl::vector<int> v;
  v.push_back(rt());
  return v.size();
};
int bad() {
  return needs_run_time(); // expected-error {{call to immediate function}} expected-note@* 0+ {{}}
}

// An empty one holds no memory: it can be a constexpr variable.
constexpr gtl::vector<int> empty;
constexpr gtl::string empty_string;
