// recon/spec/behavior.md 17.6: gtl::vector is one class template with
// std::vector's interface: its arguments are deduced as std::vector's, and
// every gtl::vector<T> is a specialization of gtl::vector.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -fsyntax-only -std=c++26 -Xclang -freflection -Xclang -ftoken-injection -Wall -Werror %s

#include <gtl/reflect>
#include <gtl/vector>
#include <string>
#include <vector>

consteval bool deduced() {
  gtl::vector a{1, 2, 3};
  gtl::vector b{std::string("x")};
  std::vector<int> s{4, 5};
  gtl::vector c(s);
  gtl::vector d(s.begin(), s.end());
  gtl::vector e(2, 'q');
  gtl::vector f = a;
  return std::is_same_v<decltype(a), gtl::vector<int>> &&
         std::is_same_v<decltype(b), gtl::vector<std::string>> &&
         std::is_same_v<decltype(c), gtl::vector<int>> &&
         std::is_same_v<decltype(d), gtl::vector<int>> &&
         std::is_same_v<decltype(e), gtl::vector<char>> &&
         std::is_same_v<decltype(f), gtl::vector<int>> && a.size() == 3 &&
         b.size() == 1 && d.size() == 2 && e.size() == 2 && f.size() == 3;
}
static_assert(deduced());

static_assert(gtl::is_specialization_of(^^gtl::vector<int>, ^^gtl::vector));
static_assert(gtl::is_specialization_of(^^gtl::vector<std::string>, ^^gtl::vector));
static_assert(!gtl::is_specialization_of(^^std::vector<int>, ^^gtl::vector));

template <class _Tp> consteval std::size_t count(const gtl::vector<_Tp> &v) {
  return v.size();
}
static_assert(count(gtl::vector<int>{1, 2}) == 2);
static_assert(count(gtl::vector<std::string>{"a"}) == 1);
