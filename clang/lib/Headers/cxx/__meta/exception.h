/*===---- __meta/exception.h - <meta>: std::meta::exception (P3560) --------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 */

#ifndef __CLANG_META_EXCEPTION_H
#define __CLANG_META_EXCEPTION_H

#include <__meta/core.h>

// std::meta::exception (P3560R2) is the exception the metafunctions throw.
//
// It works with any standard library, or none:
// - With a C++20 library (libstdc++ or libc++), its constructors take
//   u8string_view / string_view and a source_location, as specified.
// - With a library whose std::exception is constexpr (P3378R2:
//   __cpp_lib_constexpr_exceptions >= 202502L), it derives from
//   std::exception, so `catch (const std::exception &)` catches it. Today
//   neither libstdc++ (only with __cpp_constexpr_exceptions, which Clang does
//   not define yet) nor libc++ provides that; the class is then standalone
//   with the same members, and switches to the base when the library does.
// - Without a library (-nostdinc++), its constructors take NUL-terminated
//   strings and it has no where().
// The text is held in storage allocated during constant evaluation (the class
// has consteval constructors only, so its objects never reach run time).

#if __has_include(<version>)
#include <version>
#endif
#if __has_include(<string_view>) && __has_include(<source_location>)
#include <source_location>
#include <string_view>
#endif
#if defined(__cpp_lib_constexpr_exceptions) &&                                 \
    __cpp_lib_constexpr_exceptions >= 202502L && __has_include(<exception>)
#include <exception>
#define __CLANG_META_EXCEPTION_BASE 1
#else
#define __CLANG_META_EXCEPTION_BASE 0
#endif
#if defined(__cpp_lib_string_view) && defined(__cpp_lib_source_location)
#define __CLANG_META_EXCEPTION_STD 1
#else
#define __CLANG_META_EXCEPTION_STD 0
#endif

namespace std {
namespace meta {

#if defined(__cpp_lib_source_location)
// What the compiler gives for a source location (__builtin_source_location(),
// the thrower below, source_location_of) and the source_location made of it.
#ifdef _MSVC_STL_VERSION
// The MS STL's source_location has no __impl and is made with
// current(line, column, file, function). The compiler fills this structure
// in its place (found by name: SemaMetaNames.cpp; the thrower's parameter).
struct __location {
  const char *_M_file_name;
  const char *_M_function_name;
  unsigned _M_line;
  unsigned _M_column;
};
using __location_ptr = const __location *;
consteval source_location __make_location(__location_ptr __p) {
  return __p ? source_location::current(__p->_M_line, __p->_M_column,
                                        __p->_M_file_name,
                                        __p->_M_function_name)
             : source_location();
}
#else
using __location_ptr = decltype(__builtin_source_location());
consteval source_location __make_location(__location_ptr __p) {
  return source_location::current(__p);
}
#endif
#endif

#if __has_feature(cxx_exceptions)
// The thrower of metafunction errors: the constant evaluator calls it with the
// text of the error, a reflection of the metafunction that failed (the one
// the program called) and, with source_location, the location of that call.
// Its name and signature are a contract with
// clang/lib/AST/ByteCode/InterpBuiltinMeta.cpp (findMetaExceptionThrower).
#if __CLANG_META_EXCEPTION_STD
consteval void __throw_meta_exception(const char8_t *__what,
                                      __SIZE_TYPE__ __len, info __from,
                                      __location_ptr __where);
#else
consteval void __throw_meta_exception(const char8_t *__what,
                                      __SIZE_TYPE__ __len, info __from);
#endif
#endif

class exception
#if __CLANG_META_EXCEPTION_BASE
    : public ::std::exception
#endif
{
  char8_t *__u8what_ = nullptr; // UTF-8, NUL-terminated
  char *__what_ = nullptr;      // ordinary literal encoding (UTF-8 in Clang)
  __SIZE_TYPE__ __len_ = 0;
  info __from_;
#if __CLANG_META_EXCEPTION_STD
  source_location __where_;
#endif

  template <class _CharT>
  constexpr void __assign(const _CharT *__s, __SIZE_TYPE__ __n) {
    __len_ = __n;
    __u8what_ = new char8_t[__n + 1];
    __what_ = new char[__n + 1];
    for (__SIZE_TYPE__ __i = 0; __i != __n; ++__i) {
      __u8what_[__i] = static_cast<char8_t>(__s[__i]);
      __what_[__i] = static_cast<char>(__s[__i]);
    }
    __u8what_[__n] = 0;
    __what_[__n] = 0;
  }

  template <class _CharT>
  static constexpr __SIZE_TYPE__ __length(const _CharT *__s) {
    __SIZE_TYPE__ __n = 0;
    while (__s[__n])
      ++__n;
    return __n;
  }

  constexpr void __release() noexcept {
    delete[] __u8what_;
    delete[] __what_;
    __u8what_ = nullptr;
    __what_ = nullptr;
    __len_ = 0;
  }

  constexpr void __steal(exception &__o) noexcept {
    __u8what_ = __o.__u8what_;
    __what_ = __o.__what_;
    __len_ = __o.__len_;
    __o.__u8what_ = nullptr;
    __o.__what_ = nullptr;
    __o.__len_ = 0;
  }

#if __has_feature(cxx_exceptions)
#if __CLANG_META_EXCEPTION_STD
  friend consteval void
  __throw_meta_exception(const char8_t *, __SIZE_TYPE__, info,
                         __location_ptr);
#else
  friend consteval void __throw_meta_exception(const char8_t *, __SIZE_TYPE__,
                                               info);
#endif
#endif

  struct __text {
    const char8_t *__s;
    __SIZE_TYPE__ __n;
  };
#if __CLANG_META_EXCEPTION_STD
  consteval exception(__text __what, info __from,
                      source_location __where = source_location::current())
      : __from_(__from), __where_(__where) {
    __assign(__what.__s, __what.__n);
  }
#else
  consteval exception(__text __what, info __from) : __from_(__from) {
    __assign(__what.__s, __what.__n);
  }
#endif

public:
#if __CLANG_META_EXCEPTION_STD
  consteval exception(u8string_view __what, info __from,
                      source_location __where =
                          source_location::current()) noexcept
      : __from_(__from), __where_(__where) {
    __assign(__what.data(), __what.size());
  }
  consteval exception(string_view __what, info __from,
                      source_location __where =
                          source_location::current()) noexcept
      : __from_(__from), __where_(__where) {
    __assign(__what.data(), __what.size());
  }
#else
  consteval exception(const char8_t *__what, info __from) noexcept
      : __from_(__from) {
    __assign(__what, __length(__what));
  }
  consteval exception(const char *__what, info __from) noexcept
      : __from_(__from) {
    __assign(__what, __length(__what));
  }
#endif

  constexpr exception(const exception &__o)
      :
#if __CLANG_META_EXCEPTION_BASE
        ::std::exception(__o),
#endif
        __from_(__o.__from_)
#if __CLANG_META_EXCEPTION_STD
        ,
        __where_(__o.__where_)
#endif
  {
    if (__o.__u8what_)
      __assign(__o.__u8what_, __o.__len_);
  }

  constexpr exception(exception &&__o) noexcept
      :
#if __CLANG_META_EXCEPTION_BASE
        ::std::exception(__o),
#endif
        __from_(__o.__from_)
#if __CLANG_META_EXCEPTION_STD
        ,
        __where_(__o.__where_)
#endif
  {
    __steal(__o);
  }

  constexpr exception &operator=(const exception &__o) {
    if (this != &__o) {
      __release();
      if (__o.__u8what_)
        __assign(__o.__u8what_, __o.__len_);
      __from_ = __o.__from_;
#if __CLANG_META_EXCEPTION_STD
      __where_ = __o.__where_;
#endif
    }
    return *this;
  }

  constexpr exception &operator=(exception &&__o) noexcept {
    if (this != &__o) {
      __release();
      __steal(__o);
      __from_ = __o.__from_;
#if __CLANG_META_EXCEPTION_STD
      __where_ = __o.__where_;
#endif
    }
    return *this;
  }

#if __CLANG_META_EXCEPTION_BASE
  constexpr ~exception() override { __release(); }
  constexpr const char *what() const noexcept override {
    return __what_ ? __what_ : "";
  }
#else
  constexpr virtual ~exception() { __release(); }
  constexpr virtual const char *what() const noexcept {
    return __what_ ? __what_ : "";
  }
#endif

#if __CLANG_META_EXCEPTION_STD
  consteval u8string_view u8what() const noexcept {
    return __u8what_ ? u8string_view(__u8what_, __len_) : u8string_view();
  }
  consteval source_location where() const noexcept { return __where_; }
#else
  consteval const char8_t *u8what() const noexcept {
    return __u8what_ ? __u8what_ : u8"";
  }
#endif
  consteval info from() const noexcept { return __from_; }
};

#if __has_feature(cxx_exceptions)
// Named in full: the uncaught-exception note prints the type as written.
#if __CLANG_META_EXCEPTION_STD
consteval void __throw_meta_exception(const char8_t *__what,
                                      __SIZE_TYPE__ __len, info __from,
                                      __location_ptr __where) {
  throw std::meta::exception(exception::__text{__what, __len}, __from,
                             __make_location(__where));
}
#else
consteval void __throw_meta_exception(const char8_t *__what,
                                      __SIZE_TYPE__ __len, info __from) {
  throw std::meta::exception(exception::__text{__what, __len}, __from);
}
#endif
#endif

// An error of a precondition <meta> checks itself: the evaluator reports it
// as it reports the errors of the builtins (thrown as std::meta::exception
// with from() the metafunction the program called and where() that call, or,
// without exceptions, a note), through __builtin_meta_library_error.
[[noreturn]] consteval void __library_error(const char *__what) {
  __SIZE_TYPE__ __n = 0;
  while (__what[__n])
    ++__n;
  (void)__builtin_meta_library_error(__what, __n);
  __builtin_unreachable();
}

#if __has_include(<string_view>)
/// Throws std::meta::exception whose from() is the function the program
/// called (the first call on the evaluation's stack made from outside system
/// headers) and whose where() is that call's location, as <meta>'s own
/// checks do (recon/spec/behavior.md 17).
[[noreturn]] consteval void library_error(::std::string_view __what) {
  (void)__builtin_meta_library_error(__what.data(), __what.size());
  __builtin_unreachable();
}
#endif

/// A hash of the reflection __r: equal reflections give equal values (17).
consteval __SIZE_TYPE__ hash_of(info __r) { return __builtin_meta_hash(__r); }

} // namespace meta
} // namespace std

#undef __CLANG_META_EXCEPTION_BASE
#undef __CLANG_META_EXCEPTION_STD

#endif // __CLANG_META_EXCEPTION_H
