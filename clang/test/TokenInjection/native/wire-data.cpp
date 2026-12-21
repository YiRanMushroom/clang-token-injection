// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fsyntax-only -Xclang -verify %s
// recon/spec/behavior.md 4.2: std::meta::wire<T>, wire_data, bad_wire, and the
// specializations of the library.

#include <meta>
#include <deque>
#include <expected>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <array>
#include <list>
#include <forward_list>
#include <unordered_map>
#include <vector>

using namespace std::meta;

static_assert(sizeof(wire_data) == sizeof(void *));
static_assert(alignof(wire_data) == alignof(void *));

template <class T> constexpr bool round_trip(const T &v) {
  return wire<T>::from(wire<T>::to(v)) == v;
}

template <class T> constexpr bool bytes_round_trip(const T &v) {
  std::string s;
  wire<T>::to(v).__serialize(s);
  const char *p = s.data();
  return wire<T>::from(wire_data::__parse(p, s.data() + s.size())) == v &&
         p == s.data() + s.size();
}

// The arithmetic types.
static_assert(round_trip(true) && round_trip('x') && round_trip(-5) &&
              round_trip(7u) && round_trip(-1LL) && round_trip(~0ULL) &&
              round_trip(2.5) && round_trip(1.5f) && round_trip(0.1L) &&
              round_trip(u8'x'));
static_assert(bytes_round_trip(0.1L) && bytes_round_trip(-3) &&
              bytes_round_trip(~0ULL) && bytes_round_trip(std::string("a\0b", 3)));

// as<T>: exact representation, whatever type the value was made from.
static_assert(wire_data(3).as<double>() == 3.0);
static_assert(wire_data(3.0).as<int>() == 3);
static_assert(wire_data(200).as<unsigned char>() == 200);
static_assert(wire_data(1).as<bool>());

constexpr bool throws_bad_wire(auto f) {
  try {
    f();
  } catch (const bad_wire &) {
    return true;
  }
  return false;
}
static_assert(throws_bad_wire([] { return wire_data(300).as<unsigned char>(); }));
static_assert(throws_bad_wire([] { return wire_data(-1).as<unsigned>(); }));
static_assert(throws_bad_wire([] { return wire_data(2.5).as<int>(); }));
static_assert(throws_bad_wire([] { return wire_data(0.1).as<float>(); }));
static_assert(throws_bad_wire([] { return wire_data(2).as<bool>(); }));
static_assert(throws_bad_wire([] { return wire_data((1LL << 53) + 1).as<double>(); }));
static_assert(throws_bad_wire([] { return wire_data("s").as<int>(); }));
static_assert(throws_bad_wire([] { return wire_data(1).as<std::string>(); }));
static_assert(throws_bad_wire([] { return wire_data::list({}).as<int>(); }));
static_assert(throws_bad_wire([] { return wire_data(1).size(); }));
static_assert(throws_bad_wire([] { return wire_data(1)[0]; }));
static_assert(throws_bad_wire([] { return wire_data::list({wire_data(1)})[1]; }));

// What a wire_data holds.
static_assert(wire_data(1).is_number() && wire_data(2.5).is_number() &&
              wire_data((unsigned __int128)1 << 100).is_number());
static_assert(!wire_data(1).is_string() && !wire_data(1).is_list());
static_assert(wire_data("s").is_string() && !wire_data("s").is_number());
static_assert(wire_data::list({}).is_list() &&
              wire_data::list({wire_data(1)}).is_list());
static_assert(throws_bad_wire([] {
  wire_data d(1);
  wire_data e(std::move(d));
  return d.is_number();
}));

// The handles of native code are made only from what the compiler gives:
// their constructors from raw values are not accessible.
namespace nat = std::meta::native;
template <class T, class... A> concept makes = requires(A... a) { T(a...); };
static_assert(!makes<nat::info, unsigned long long, int> &&
              !makes<nat::token, nat::info, int> &&
              !makes<nat::token_sequence, nat::info, int> &&
              !makes<nat::access_context, nat::info, nat::info, int>);
static_assert(makes<nat::info> && makes<nat::token> && makes<nat::token_sequence>);

// Lists; copying copies all of it.
static_assert([] {
  wire_data d = wire_data::list({wire_data(1), wire_data("two"),
                                 wire_data::list({wire_data(3.0)})});
  wire_data c = d;
  return c.size() == 3 && c[0].as<int>() == 1 && c[1].as<std::string>() == "two" &&
         c[2][0].as<double>() == 3.0 && d.size() == 3;
}());

// Enumerations, as the underlying value.
enum class color : unsigned char { red = 1, blue = 200 };
enum plain { a = -4 };
static_assert(round_trip(color::blue) && round_trip(a));
static_assert(wire<color>::to(color::blue).as<int>() == 200);

// std::string, the containers, pair, tuple, optional, expected.
static_assert(round_trip(std::string("hello")));
static_assert(round_trip(std::vector<int>{1, 2, 3}));
static_assert(round_trip(std::vector<std::vector<std::string>>{{"a"}, {}, {"b", "c"}}));
static_assert(round_trip(std::pair<int, std::string>{1, "x"}));
static_assert(round_trip(std::tuple<int, double, std::string>{1, 2.5, "y"}));
static_assert(round_trip(std::tuple<>{}));
static_assert(round_trip(std::optional<int>{4}) && round_trip(std::optional<int>{}));
static_assert(round_trip(std::expected<double, std::string>{2.0}));
static_assert(round_trip(std::expected<double, int>{std::unexpect, 3}));
static_assert(round_trip(std::array<int, 3>{1, 2, 3}));
// A vector or array of numbers is one list of values stored as they are; it
// reads like any list.
static_assert([] {
  wire_data d = wire<std::vector<short>>::to({-1, 2, -3});
  wire_data e = wire<std::array<color, 2>>::to({color::red, color::blue});
  wire_data f = wire<std::vector<double>>::to({0.5});
  return d.size() == 3 && d[0].as<int>() == -1 && d[2].as<long>() == -3 &&
         e[1].as<int>() == 200 && f[0].as<double>() == 0.5 &&
         wire<std::vector<long>>::from(d) == std::vector<long>{-1, 2, -3} &&
         wire<std::vector<short>>::from(wire_data::list({wire_data(4)})) ==
             std::vector<short>{4} &&
         wire<std::vector<unsigned char>>::from(
             wire<std::vector<int>>::to({255}))[0] == 255;
}());
static_assert(throws_bad_wire([] {
  return wire<std::vector<unsigned char>>::from(wire<std::vector<int>>::to({256}));
}));
static_assert(round_trip(std::vector<bool>{true, false}) &&
              round_trip(std::array<bool, 2>{false, true}) &&
              round_trip(std::vector<char>{'a', 'b'}));
static_assert(throws_bad_wire([] {
  return wire<std::array<int, 3>>::from(wire<std::vector<int>>::to({1, 2}));
}));
// Not constexpr in the library: only whether they cross.
static_assert(__wire_crosses<std::deque<int>> && __wire_crosses<std::list<int>> &&
              __wire_crosses<std::forward_list<int>> && __wire_crosses<std::set<int>> &&
              __wire_crosses<std::map<int, std::string>>);
std::unordered_map<std::string, int> um;
static_assert(__wire_crosses<decltype(um)>);

// What does not cross.
struct no_wire { int x; };
static_assert(!__wire_crosses<no_wire>);
static_assert(!__wire_crosses<int *>);
static_assert(!__wire_crosses<const int>);
static_assert(!__wire_crosses<int &>);
static_assert(!__wire_crosses<std::string_view>);
static_assert(__wire_crosses<info>); // a handle of the native call (4.4)
static_assert(!__wire_crosses<std::vector<no_wire>>);
static_assert(!__wire_crosses<std::vector<int *>>);

// A specialization written by hand.
namespace geo { struct point { double x, y; bool operator==(const point &) const = default; }; }
template <> struct std::meta::wire<geo::point> {
  static constexpr wire_data to(const geo::point &p) {
    return wire_data::list({wire<double>::to(p.x), wire<double>::to(p.y)});
  }
  static constexpr geo::point from(const wire_data &d) {
    return {wire<double>::from(d[0]), wire<double>::from(d[1])};
  }
};
static_assert(round_trip(geo::point{1, 2}));
static_assert(round_trip(std::vector<geo::point>{{1, 2}, {3, 4}}));

// A wire_data holds allocated memory: it lives only inside one evaluation.
constexpr wire_data d = wire<int>::to(1); // expected-error {{must be initialized by a constant expression}} \
                                          // expected-note {{allocation performed here was not deallocated}}
// The same with -fexperimental-macro-support:
// RUN: mkdir -p %t.d && cd %t.d/../..
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fexperimental-macro-support -fsyntax-only -Xclang -verify %s
