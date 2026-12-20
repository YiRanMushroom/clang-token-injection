// <gtl/text> (recon/spec/behavior.md 17.3): constexpr text.
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Wall -Werror %s
// RUN: %clang -fsyntax-only -std=c++26 -Xclang -freflection -Wall -Werror %s -fexperimental-new-constant-interpreter

#include <cstdint>
#include <limits>
#include <gtl/text>

// The examples of the specification.
static_assert(gtl::to_string(-42) == "-42");
static_assert(gtl::to_string(2.5) == "2.5");
static_assert(gtl::cat("line ", 7, ": ", std::string_view("bad")) == "line 7: bad");

// Integers.
static_assert(gtl::to_string(0) == "0");
static_assert(gtl::to_string(std::numeric_limits<std::int64_t>::min()) ==
              "-9223372036854775808");
static_assert(gtl::to_string(std::numeric_limits<std::uint64_t>::max()) ==
              "18446744073709551615");
static_assert(gtl::to_string(true) == "1");

// Floating: the shortest form that reads back the same; fixed or scientific,
// whichever is shorter, fixed on a tie.
static_assert(gtl::to_string(0.1) == "0.1");
static_assert(gtl::to_string(0.1 + 0.2) == "0.30000000000000004");
static_assert(gtl::to_string(1.0) == "1");
static_assert(gtl::to_string(0.5) == "0.5");
static_assert(gtl::to_string(100.0) == "100");
static_assert(gtl::to_string(10000.0) == "10000");     // tie with 1e+04
static_assert(gtl::to_string(100000.0) == "1e+05");
static_assert(gtl::to_string(1e21) == "1e+21");
static_assert(gtl::to_string(1e-7) == "1e-07");
static_assert(gtl::to_string(123456.789) == "123456.789");
static_assert(gtl::to_string(1.5e300) == "1.5e+300");
static_assert(gtl::to_string(9007199254740992.0) == "9007199254740992");   // 2^53
// A whole number in fixed form beyond its shortest digits: all of them, as
// std::to_chars writes them.
static_assert(gtl::to_string(0x1p60) == "1152921504606846976");
static_assert(gtl::to_string(1742267765724840960.0) == "1742267765724840960");
static_assert(gtl::to_string(-5267145897839137792.0) == "-5267145897839137792");
static_assert(gtl::to_string(190944592.0f) == "190944592");
static_assert(gtl::to_string(std::numeric_limits<double>::max()) ==
              "1.7976931348623157e+308");
static_assert(gtl::to_string(std::numeric_limits<double>::min()) ==
              "2.2250738585072014e-308");
static_assert(gtl::to_string(std::numeric_limits<double>::denorm_min()) ==
              "5e-324");
static_assert(gtl::to_string(2 * std::numeric_limits<double>::denorm_min()) ==
              "1e-323");
static_assert(gtl::to_string(-0.0) == "-0");
static_assert(gtl::to_string(-2.5) == "-2.5");
static_assert(gtl::to_string(std::numeric_limits<double>::infinity()) == "inf");
static_assert(gtl::to_string(-std::numeric_limits<double>::infinity()) == "-inf");
static_assert(gtl::to_string(std::numeric_limits<double>::quiet_NaN()) == "nan");

// float and long double: shortest for their own precision.
static_assert(gtl::to_string(0.1f) == "0.1");
static_assert(gtl::to_string(16777216.0f) == "16777216");
static_assert(gtl::to_string(std::numeric_limits<float>::max()) == "3.4028235e+38");
static_assert(gtl::to_string(0.1L) == "0.1");

// cat: characters as characters, character pointers, std::string.
static_assert(gtl::cat('a', "b", std::string("c"), 1.5, -3) == "abc1.5-3");
static_assert(gtl::cat() == "");

// Usable at run time too.
int main() { return gtl::cat("x", 1) == "x1" ? 0 : 1; }
