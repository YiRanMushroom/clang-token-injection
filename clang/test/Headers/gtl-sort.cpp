// gtl::sort (recon/spec/behavior.md 17.6) sorts a gtl::vector or a range of
// objects, stably, also with a comparator that is an immediate function (one using
// gtl::string's consteval comparisons).
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Wall -Xclang -verify %s -fexperimental-new-constant-interpreter
// expected-no-diagnostics

#include <gtl/string>
#include <gtl/vector>
#include <meta>

// Raw-storable elements, the default order and another.
consteval bool numbers() {
  gtl::vector<int> v{5, -1, 3, 3, 0, 9, 2};
  gtl::sort(v);
  bool up = v == gtl::vector<int>{-1, 0, 2, 3, 3, 5, 9};
  gtl::sort(v, [](int a, int b) { return a > b; });
  bool down = v == gtl::vector<int>{9, 5, 3, 3, 2, 0, -1};
  gtl::vector<int> none, one{7};
  gtl::sort(none);
  gtl::sort(one);
  return up && down && none.empty() && one[0] == 7;
}
static_assert(numbers());

// Objects: gtl::string, by its consteval operator<.
consteval bool strings() {
  gtl::vector<gtl::string> v{"pear", "apple", "fig", "banana", "apple"};
  gtl::sort(v);
  return v == gtl::vector<gtl::string>{"apple", "apple", "banana", "fig", "pear"};
}
static_assert(strings());

// A struct by a gtl::string member: the comparator is an immediate function.
struct item {
  gtl::string name;
  int value;
};
consteval bool items() {
  gtl::vector<item> v;
  v.push_back({"VK_B", 2});
  v.push_back({"VK_C", 3});
  v.push_back({"VK_A", 1});
  gtl::sort(v, [](const item &a, const item &b) { return a.name < b.name; });
  return v[0].value == 1 && v[1].value == 2 && v[2].value == 3;
}
static_assert(items());

// Stable: equal elements keep their order (two enumerators with one key).
consteval bool stable() {
  gtl::vector<item> v;
  v.push_back({"b", 1});
  v.push_back({"a", 2});
  v.push_back({"b", 3});
  v.push_back({"a", 4});
  v.push_back({"b", 5});
  gtl::sort(v, [](const item &a, const item &b) { return a.name < b.name; });
  gtl::vector<int> keys{1, 2, 3, 2, 1, 3};
  gtl::sort(keys);
  return v[0].value == 2 && v[1].value == 4 && v[2].value == 1 &&
         v[3].value == 3 && v[4].value == 5 &&
         keys == gtl::vector<int>{1, 1, 2, 2, 3, 3};
}
static_assert(stable());

// A range of objects through pointers.
consteval bool range() {
  gtl::string s[] = {"c", "a", "b"};
  gtl::sort(s, s + 3);
  return s[0] == "a" && s[1] == "b" && s[2] == "c";
}
static_assert(range());

// Many elements: every order of a pattern ends sorted.
consteval bool many() {
  gtl::vector<unsigned> v;
  for (unsigned i = 0; i != 500; ++i)
    v.push_back((i * 7919u) % 503u);
  gtl::sort(v);
  for (std::size_t i = 1; i != v.size(); ++i)
    if (v[i - 1] > v[i])
      return false;
  return v.size() == 500;
}
static_assert(many());
