// recon/spec/behavior.md 17.6: gtl::string and gtl::vector check their own
// positions as std::string and std::vector do: at() and the position of
// insert, erase, replace and append throw std::out_of_range.
// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -fsyntax-only -std=c++26 -Xclang -freflection -Xclang -ftoken-injection -Wall -Werror %s

#include <gtl/string>
#include <gtl/vector>
#include <stdexcept>
#include <string>

#define THROWS_OUT_OF_RANGE(name, ...)                                         \
  consteval bool name() {                                                      \
    try {                                                                      \
      __VA_ARGS__;                                                             \
    } catch (const std::out_of_range &) {                                      \
      return true;                                                             \
    }                                                                          \
    return false;                                                              \
  }                                                                            \
  static_assert(name());

THROWS_OUT_OF_RANGE(string_at, gtl::string s = "ab"; (void)s.at(2))
THROWS_OUT_OF_RANGE(string_erase, gtl::string s = "ab"; s.erase(3))
THROWS_OUT_OF_RANGE(string_insert, gtl::string s = "ab"; s.insert(3, "x"))
THROWS_OUT_OF_RANGE(string_replace, gtl::string s = "ab"; s.replace(3, 1, "x"))
THROWS_OUT_OF_RANGE(string_append, gtl::string s = "ab";
                    s.append(std::string_view("xy"), 3))
THROWS_OUT_OF_RANGE(string_substr, gtl::string s = "ab"; (void)s.substr(3))
THROWS_OUT_OF_RANGE(raw_vector_at, gtl::vector<int> v = {1}; (void)v.at(1))
THROWS_OUT_OF_RANGE(heap_vector_at, gtl::vector<std::string> v = {"a"};
                    (void)v.at(1))
THROWS_OUT_OF_RANGE(heap_vector_const_at,
                    const gtl::vector<std::string> v = {"a"}; (void)v.at(1))
