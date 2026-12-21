/*===---- __meta/diag.h - <meta>: compile-time diagnostics -----------------===
 *
 * Copyright 2026 Jump Trading LLC
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * P2758 (D2758R6): emitting messages at compile time.
 *
 * Adapted from brevzin/llvm-project@f5231523 (branch compiler-explorer/barry;
 * libcxx/include/debugging, Copyright 2026 Bloomberg Finance L.P. on that
 * file): the tag-string and the overload set. Ours: in the resource <meta>,
 * working with any standard library or none (as __meta/exception.h), and the
 * messages reported at the caller's call (kind | 16, GCC's convention).
 */

#ifndef __CLANG_META_DIAG_H
#define __CLANG_META_DIAG_H

#include <__meta/core.h>

#if __has_include(<string_view>)
#include <string_view>
#endif

#if __has_builtin(__builtin_constexpr_diag)

namespace std {

// The exposition-only tag-string: a compile-time string of letters, digits,
// '_', '-' and '='. A bad tag is diagnosed where the tag is constructed.
struct __tag_string {
  const char *__s_;
  __SIZE_TYPE__ __n_;

#if defined(__cpp_lib_string_view)
  template <class _Tp>
    requires requires(const _Tp &__t) { string_view(__t); }
  consteval __tag_string(const _Tp &__t)
      : __s_(string_view(__t).data()), __n_(string_view(__t).size()) {
    __check();
  }
#else
  consteval __tag_string(const char *__s)
      : __s_(__s), __n_(__builtin_strlen(__s)) {
    __check();
  }
#endif

  consteval void __check() const {
    for (__SIZE_TYPE__ __i = 0; __i != __n_; ++__i) {
      char __c = __s_[__i];
      if (!((__c >= 'a' && __c <= 'z') || (__c >= 'A' && __c <= 'Z') ||
            (__c >= '0' && __c <= '9') || __c == '_' || __c == '-' ||
            __c == '=')) {
        // The builtin rejects the tag: this constructor is not a constant
        // expression.
        __builtin_constexpr_diag(2, __s_, __n_, "", 0);
        break;
      }
    }
  }
};

#if defined(__cpp_lib_string_view)
#define __CLANG_META_DIAG(_Kind, _Tag, _Msg)                                   \
  __builtin_constexpr_diag((_Kind) | 16, (_Tag).__s_, (_Tag).__n_,             \
                           (_Msg).data(), (_Msg).size())
#else
// Without a standard library: NUL-terminated messages.
template <class _CharT>
constexpr __SIZE_TYPE__ __meta_diag_length(const _CharT *__s) {
  __SIZE_TYPE__ __n = 0;
  while (__s[__n])
    ++__n;
  return __n;
}
#define __CLANG_META_DIAG(_Kind, _Tag, _Msg)                                   \
  __builtin_constexpr_diag((_Kind) | 16, (_Tag).__s_, (_Tag).__n_, (_Msg),     \
                           ::std::__meta_diag_length(_Msg))
#endif

// constexpr_print_str prints the message __msg, tagged __tag, when a
// constant evaluation calls it; at run time it does nothing.
// constexpr_warning_str does the same as a warning, which the tag names.
#if defined(__cpp_lib_string_view)
constexpr void constexpr_print_str(string_view __msg) noexcept {
  __CLANG_META_DIAG(0, __tag_string(""), __msg);
}
constexpr void constexpr_print_str(u8string_view __msg) noexcept {
  __CLANG_META_DIAG(0, __tag_string(""), __msg);
}
constexpr void constexpr_print_str(__tag_string __tag,
                                   string_view __msg) noexcept {
  __CLANG_META_DIAG(0, __tag, __msg);
}
constexpr void constexpr_print_str(__tag_string __tag,
                                   u8string_view __msg) noexcept {
  __CLANG_META_DIAG(0, __tag, __msg);
}
constexpr void constexpr_warning_str(__tag_string __tag,
                                     string_view __msg) noexcept {
  __CLANG_META_DIAG(1, __tag, __msg);
}
constexpr void constexpr_warning_str(__tag_string __tag,
                                     u8string_view __msg) noexcept {
  __CLANG_META_DIAG(1, __tag, __msg);
}
// constexpr_error_str reports an error at the caller, which makes the
// program ill-formed, and returns: the evaluation goes on (kind 3).
constexpr void constexpr_error_str(__tag_string __tag,
                                   string_view __msg) noexcept {
  __CLANG_META_DIAG(3, __tag, __msg);
}
constexpr void constexpr_error_str(__tag_string __tag,
                                   u8string_view __msg) noexcept {
  __CLANG_META_DIAG(3, __tag, __msg);
}
// An evaluation of a call to consteval_error_str reports the error and ends
// there: the call never returns.
[[noreturn]] consteval void consteval_error_str(__tag_string __tag,
                                                string_view __msg) noexcept {
  __CLANG_META_DIAG(2, __tag, __msg);
  __builtin_unreachable();
}
[[noreturn]] consteval void consteval_error_str(__tag_string __tag,
                                                u8string_view __msg) noexcept {
  __CLANG_META_DIAG(2, __tag, __msg);
  __builtin_unreachable();
}

// The errors <meta> and gtl raise themselves, written as the compiler
// writes its own: the error __msg and, if given, the note __note,
// at the program's call (the first outside system headers). __meta_report
// goes on (more errors may follow); __meta_error, and __meta_end after
// reports, end the evaluation there.
constexpr void __meta_report(string_view __msg,
                             string_view __note = {}) noexcept {
  __CLANG_META_DIAG(3 | 32, __tag_string(""), __msg);
  if (__note.size())
    __CLANG_META_DIAG(0 | 32, __tag_string(""), __note);
}
[[noreturn]] consteval void __meta_end() noexcept {
  __CLANG_META_DIAG(2 | 32, __tag_string(""), string_view());
  __builtin_unreachable();
}
[[noreturn]] consteval void __meta_error(string_view __msg,
                                         string_view __note = {}) noexcept {
  __meta_report(__msg, __note);
  __meta_end();
}
#else
constexpr void constexpr_print_str(const char *__msg) noexcept {
  __CLANG_META_DIAG(0, __tag_string(""), __msg);
}
constexpr void constexpr_print_str(const char8_t *__msg) noexcept {
  __CLANG_META_DIAG(0, __tag_string(""), __msg);
}
constexpr void constexpr_print_str(__tag_string __tag,
                                   const char *__msg) noexcept {
  __CLANG_META_DIAG(0, __tag, __msg);
}
constexpr void constexpr_print_str(__tag_string __tag,
                                   const char8_t *__msg) noexcept {
  __CLANG_META_DIAG(0, __tag, __msg);
}
constexpr void constexpr_warning_str(__tag_string __tag,
                                     const char *__msg) noexcept {
  __CLANG_META_DIAG(1, __tag, __msg);
}
constexpr void constexpr_warning_str(__tag_string __tag,
                                     const char8_t *__msg) noexcept {
  __CLANG_META_DIAG(1, __tag, __msg);
}
constexpr void constexpr_error_str(__tag_string __tag,
                                   const char *__msg) noexcept {
  __CLANG_META_DIAG(3, __tag, __msg);
}
constexpr void constexpr_error_str(__tag_string __tag,
                                   const char8_t *__msg) noexcept {
  __CLANG_META_DIAG(3, __tag, __msg);
}
[[noreturn]] consteval void consteval_error_str(__tag_string __tag,
                                                const char *__msg) noexcept {
  __CLANG_META_DIAG(2, __tag, __msg);
  __builtin_unreachable();
}
[[noreturn]] consteval void consteval_error_str(__tag_string __tag,
                                                const char8_t *__msg) noexcept {
  __CLANG_META_DIAG(2, __tag, __msg);
  __builtin_unreachable();
}
#endif

#undef __CLANG_META_DIAG

} // namespace std

#endif // __has_builtin(__builtin_constexpr_diag)

#endif // __CLANG_META_DIAG_H
