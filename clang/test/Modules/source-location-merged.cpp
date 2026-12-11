// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang_cc1 -std=c++20 -emit-module-interface m1.cppm -o m1.pcm
// RUN: %clang_cc1 -std=c++20 -emit-module-interface m2.cppm -o m2.pcm
// RUN: %clang_cc1 -std=c++20 -fmodule-file=m1=m1.pcm -verify one.cpp
// RUN: %clang_cc1 -std=c++20 -fmodule-file=m1=m1.pcm -fmodule-file=m2=m2.pcm -verify two.cpp

// __builtin_source_location() after imports whose global module fragments
// define std::source_location, and the header included again: the lookup of
// std::source_location::__impl finds declarations merged with the imported
// definition (one per module), not necessarily the definition itself, and
// the implementation reads the private member.

//--- sl.h
#ifndef SL_H
#define SL_H
namespace std {
class source_location {
  struct __impl {
    const char *_M_file_name;
    const char *_M_function_name;
    unsigned _M_line;
    unsigned _M_column;
  };
  const __impl *__p = nullptr;

public:
  static consteval source_location
  current(decltype(__builtin_source_location()) __x = __builtin_source_location()) {
    source_location __s;
    __s.__p = __x;
    return __s;
  }
  constexpr unsigned line() const { return __p ? __p->_M_line : 0; }
};
} // namespace std
#endif

//--- m1.cppm
module;
#include "sl.h"
export module m1;
export constexpr unsigned l1() { return std::source_location::current().line(); }

//--- m2.cppm
module;
#include "sl.h"
export module m2;
export constexpr unsigned l2() { return std::source_location::current().line(); }

//--- one.cpp
// expected-no-diagnostics
import m1;
#include "sl.h"
using P = decltype(__builtin_source_location());
constexpr P p = __builtin_source_location();
static_assert(p->_M_line == 5);
static_assert(std::source_location::current().line() == 7);

//--- two.cpp
// expected-no-diagnostics
import m1;
import m2;
#include "sl.h"
using P = decltype(__builtin_source_location());
constexpr P p = __builtin_source_location();
static_assert(p->_M_line == 6);
static_assert(std::source_location::current().line() == 8);
