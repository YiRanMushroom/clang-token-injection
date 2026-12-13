// recon/spec/behavior.md 4.4, example 4: std::meta::lookup(scope, name).

// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators \
// RUN:   -fsyntax-only -Xclang -verify %s

// expected-no-diagnostics
#include <meta>
#include <vector>
namespace app { struct Config {}; consteval { static_assert(std::meta::lookup(^^app, "Config") == ^^Config); } }
static_assert(std::meta::lookup(^^::, "Nope") == std::meta::info{});
static_assert(std::meta::lookup(^^::, ^^{ std::vector<int> }) == ^^std::vector<int>);
