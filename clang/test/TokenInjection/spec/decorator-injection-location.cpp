// REQUIRES: cxx-stdlib
// RUN: %clang %{cxx-stdlib} -std=c++26 -freflection -ftoken-injection -fdecorators -fsyntax-only -Xclang -verify %s
// expected-no-diagnostics

// What a decorator queues for a namespace or for its class is where the
// decorator is written, as what its result adds (define_outside) is.

#include <meta>
#include <source_location>
using namespace std::meta;

consteval decorator_result queued(info) {
  queue_injection(^^::, ^^{
    constexpr unsigned queued_line = std::source_location::current().line();
  });
  return keep();
}
consteval decorator_result outside(info) {
  return define_outside(^^{
    constexpr unsigned outside_line = std::source_location::current().line();
  });
}
consteval decorator_result member(info c) {
  queue_injection(c, ^^{
    static constexpr unsigned line = std::source_location::current().line();
  });
  return keep();
}

@queued
struct S {};
@outside
struct T {};
@member
struct U {};
static_assert(queued_line == 30);
static_assert(outside_line == 32);
static_assert(U::line == 34);
