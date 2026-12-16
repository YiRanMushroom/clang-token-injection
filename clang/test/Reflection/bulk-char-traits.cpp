// Strings in constant evaluation: std::char_traits<C>::assign, copy, move,
// length, compare and find run in the interpreter on a whole range of
// characters (a 2 MB std::string was 48 million steps of the library's
// per-character loops), with the same results and the same errors as the
// library's definitions. define_static_array and define_static_string of a
// contiguous range of numbers read it in one go
// (__builtin_meta_reflect_constant_array_of).

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fsyntax-only -Xclang -verify %s
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -fsyntax-only -Xclang -verify %s \
// RUN:   -Xclang -fno-experimental-new-constant-interpreter

#include <meta>
#include <string>
#include <string_view>
#include <vector>

consteval std::string big(unsigned n) { return std::string(n, 'x'); }
static_assert(big(1 << 20).size() == 1 << 20);
static_assert(big(1 << 20)[12345] == 'x');

consteval bool ops() {
  std::string s(100, 'a');           // assign
  s.replace(10, 3, "xyz");           // move / copy
  std::string t = s;                 // copy
  if (t != s || t.compare(s) != 0)   // compare
    return false;
  t[50] = 'b';
  if (!(s < t) || t.compare(s) <= 0)
    return false;
  if (s.find('x') != 10 || s.find("yz") != 11 || s.find('q') != s.npos)
    return false;
  std::string u = "\xff";            // char compares as unsigned char
  if (!(std::string("\x01") < u))
    return false;
  std::u32string w(5, U'z');
  w += U"abc";
  if (w.size() != 8 || w.find(U'a') != 5)
    return false;
  std::wstring ws = L"wide";
  return std::char_traits<wchar_t>::length(ws.c_str()) == 4 &&
         std::char_traits<char>::length(s.c_str()) == 100;
}
static_assert(ops());

// A copy that reads past what the source holds: the library's error.
consteval int overread() {
  char a[4] = {'a', 'b'};
  char b[8];
  std::char_traits<char>::copy(b, a, 6);
  return b[0];
}
static_assert(overread() == 'a'); // expected-error {{not an integral constant expression}}
// expected-note@*:* 0+ {{}}

// An uninitialized character is not read.
consteval int uninit() {
  char *p = new char[4];
  p[0] = 'a';
  std::size_t n = std::char_traits<char>::length(p);
  delete[] p;
  return int(n);
}
static_assert(uninit() == 1); // expected-error {{not an integral constant expression}}

// define_static_array / define_static_string over contiguous numbers.
enum class E : signed char { a = -3, b = 100 };
consteval auto bytes() {
  std::vector<unsigned char> v(300);
  for (unsigned i = 0; i != v.size(); ++i)
    v[i] = static_cast<unsigned char>(i * 7);
  return std::define_static_array(v);
}
static_assert(bytes().size() == 300 && bytes()[37] == static_cast<unsigned char>(37 * 7));
constexpr auto sc = std::define_static_array(std::vector<signed char>{-1, 127, -128});
static_assert(sc.size() == 3 && sc[0] == -1 && sc[2] == -128);
constexpr auto es = std::define_static_array(std::vector<E>{E::a, E::b});
static_assert(es[0] == E::a && es[1] == E::b);
constexpr auto ds = std::define_static_array(std::vector<double>{0.5, -2.0});
static_assert(ds[0] == 0.5 && ds[1] == -2.0);
constexpr auto is = std::define_static_array(std::vector<int>{1, -2, 1 << 30});
static_assert(is[2] == 1 << 30);
constexpr const char *str = std::define_static_string(std::string("hello"));
static_assert(std::string_view(str) == "hello" && str[5] == '\0');
constexpr const char *lit = std::define_static_string("lit");
static_assert(std::string_view(lit) == "lit");
// The same values give the same object.
static_assert(std::define_static_string(std::string("hello")) == str);
