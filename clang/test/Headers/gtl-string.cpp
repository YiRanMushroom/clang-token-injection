// <gtl/string> (recon/spec/behavior.md 17.6): a string on std::meta::raw memory.
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Xclang -ftoken-injection -Wall -Werror %s
// A standard library with C++26's operator+ of a string and a string_view.
// RUN: %if cxx-stdlib %{ %clang %{cxx-stdlib} -fsyntax-only -std=c++26 -Xclang -freflection -Xclang -ftoken-injection -Wall -Werror %s %}

#include <gtl/string>

consteval bool construct() {
  gtl::string e;
  gtl::string a = "abc";
  gtl::string b(std::string_view("xyz"));
  gtl::string c(std::string("q"));
  gtl::string d(3, 'z');
  return e.empty() && e.size() == 0 && a == "abc" && b == "xyz" && c == "q" &&
         d == "zzz" && a.size() == 3 && a[1] == 'b' && a.front() == 'a' &&
         a.back() == 'c' && a.at(2) == 'c' && a.c_str()[3] == '\0';
}
static_assert(construct());

consteval bool change() {
  gtl::string s = "ab";
  s += "cd";
  s += 'e';
  s.push_back('f');
  s.append(2, 'g');
  if (s != "abcdefgg") return false;
  s.insert(0, "<");
  s.insert(s.size(), ">");
  if (s != "<abcdefgg>") return false;
  s.erase(1, 2);
  if (s != "<cdefgg>") return false;
  s.replace(1, 2, "XY");
  if (s != "<XYefgg>") return false;
  s[0] = '[';
  s.pop_back();
  if (s != "[XYefgg") return false;
  s.resize(3);
  if (s != "[XY") return false;
  s.resize(5, '.');
  if (s != "[XY..") return false;
  s.clear();
  return s.empty();
}
static_assert(change());

// Every search, with each needle and position, gives what std::string_view's
// gives (R9: the text searches run in place, rfind on a primitive).
consteval bool search() {
  constexpr std::string_view hay = "aababcabcdabc";
  gtl::string s = hay;
  std::string_view needles[] = {"",    "a",   "ab",  "abc",           "abcd",
                                "c",   "x",   "bca", "aababcabcdabc", "aababcabcdabcx",
                                "dab", "aa"};
  for (std::string_view n : needles) {
    gtl::string g = n;
    for (std::size_t pos = 0; pos <= hay.size() + 2; ++pos) {
      if (s.find(n, pos) != hay.find(n, pos) || s.rfind(n, pos) != hay.rfind(n, pos) ||
          s.find(g, pos) != hay.find(n, pos) || s.rfind(g, pos) != hay.rfind(n, pos))
        return false;
    }
    if (s.rfind(n) != hay.rfind(n) || s.rfind(g) != hay.rfind(n))
      return false;
  }
  for (char c : {'a', 'b', 'c', 'd', 'x'}) {
    for (std::size_t pos = 0; pos <= hay.size() + 2; ++pos)
      if (s.find(c, pos) != hay.find(c, pos) || s.rfind(c, pos) != hay.rfind(c, pos))
        return false;
    if (s.rfind(c) != hay.rfind(c))
      return false;
  }
  gtl::string e;
  return e.rfind('a') == gtl::string::npos && e.find("") == 0 && e.rfind("") == 0 &&
         e.find("a") == gtl::string::npos;
}
static_assert(search());

consteval bool query() {
  gtl::string s = "one two one";
  return s.find("one") == 0 && s.find("one", 1) == 8 && s.rfind("one") == 8 &&
         s.rfind("one", 7) == 0 && s.find('t') == 4 && s.rfind('o') == 8 &&
         s.find("zz") == gtl::string::npos && s.substr(4, 3) == "two" &&
         s.substr(8) == "one" && s.starts_with("one") && s.ends_with("one") &&
         s.contains("two") && !s.contains("three") && s.starts_with('o') &&
         s.compare("one") > 0;
}
static_assert(query());

consteval bool compare_and_cat() {
  gtl::string a = "a", b = "b";
  std::string s = "s";
  return a < b && b > "a" && "a" == a && (a + b) == "ab" && (a + "c") == "ac" &&
         ("c" + a) == "ca" && (a + 'x') == "ax" && ('x' + a) == "xa" &&
         (a + std::string("x")) == "ax" && (std::string("x") + a) == "xa" &&
         (a + s) == "as" && (s + a) == "sa" &&
         (a + std::string_view("v")) == "av";
}
static_assert(compare_and_cat());

// Conversions: string_view (still valid after the string changes), std::string.
consteval bool convert() {
  gtl::string s = "hello";
  std::string_view v = s;
  std::string t = s;
  s += " world";
  return v == "hello" && t == "hello" && std::string_view(s) == "hello world";
}
static_assert(convert());

// identifier_of and gtl::cat.
struct Point { int x; };
static_assert(gtl::identifier_of(^^Point) == "Point");
static_assert(std::is_same_v<decltype(gtl::cat(gtl::string("a"), 1, 'c')), gtl::string>);
static_assert(gtl::cat(gtl::string("f"), 1, '_', "x", std::string_view("y")) == "f1_xy");
static_assert(std::is_same_v<decltype(gtl::cat("a", 1)), std::string>);

// A piece of id, str_lit and tokenize; like every string not interpolable.
consteval bool tokens() {
  gtl::string n = "value";
  std::meta::token_sequence u = std::meta::tokenize("int ", n, " = 1;");
  std::meta::token_sequence t = ^^{ int value = 1; };
  return std::meta::display_string_of(t) == std::meta::display_string_of(u) &&
         std::meta::id(n, 2).is("value2") &&
         std::meta::str_lit(n).is("\"value\"");
}
static_assert(tokens());
static_assert(!std::is_convertible_v<gtl::string, std::meta::token_sequence>);

// A std::string (gtl::cat's result without a gtl::string argument) goes to the
// string view overloads, as for std::string, not ambiguously to gtl::string's.
consteval bool from_std_string() {
  gtl::string s;
  s = gtl::cat("a", 1);
  s += gtl::cat("b", 2);
  s.append(std::string("c"));
  s.insert(0, std::string("<"));
  s.replace(0, 1, std::string("["));
  std::string t = "b2";
  return s == "[a1b2c" && s.find(t) == 3 && s.rfind(t) == 3 &&
         s.compare(std::string("[a1b2c")) == 0 && s.find(gtl::string("1b")) == 2;
}
static_assert(from_std_string());

// starts_with, ends_with and contains take a gtl::string, a string view, a
// character pointer or a character.
consteval bool affixes() {
  gtl::string s = "hello world", h = "hello", w = "world";
  std::string ss = "lo w";
  return s.starts_with(h) && s.ends_with(w) && s.contains(gtl::string("o w")) &&
         s.starts_with("he") && s.ends_with(std::string_view("ld")) &&
         s.contains(ss) && s.contains('w') && !s.starts_with(w) &&
         !s.ends_with(h) && !s.contains(gtl::string("xyz")) &&
         s.starts_with(gtl::string()) && !gtl::string("a").ends_with(h);
}
static_assert(affixes());
