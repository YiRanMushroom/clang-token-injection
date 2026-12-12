/*===---- __meta/native_query.h - <meta>: std::meta::native ----------------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * Asking the compiler from native code (recon/spec/behavior.md 4.4).
 *
 * Native side: namespace std::meta::native. A query is a wire_data list
 *   { name, argument... }
 * sent to the compiler through the host the compiler installed in this
 * process (GCPP_NATIVE_HOST, set by the compiler and clang-native-helper;
 * SemaNative.cpp, ClangNativeHelper.cpp). An argument is a list
 * whose first element is its kind:
 *   { "h", handle }            a reflection (native::info)
 *   { "a", handle, handle }    an access_context (scope, designating class)
 *   { "s", text }              text
 *   { "i", n } / { "u", n }    an integer / a bool or unsigned integer
 *   { "l", { handle... } }     a range of reflections
 * The compiler calls std::meta::<name> with the arguments rebuilt, at the
 * place of the native call, and answers with { 0, value } (the value encoded
 * by its type, __native_answer below) or { 1, message } (the call failed:
 * native::exception). The name may be qualified within std::meta
 * ("access_context::current").
 *
 * The functions of std::meta::native are generated from one table,
 * native_queries.def: a name and the kind of its result. Arguments are
 * encoded by their own types, and the compiler chooses the std::meta
 * function as a call written there would.
 *
 * Program side: __native_answer, evaluated by the compiler to encode the
 * result of the std::meta call (__builtin_ti_native(7) hands the bytes over;
 * __builtin_ti_native(8, v) registers a value of any type as a handle of the
 * running native call).
 */

#ifndef __CLANG_META_NATIVE_QUERY_H
#define __CLANG_META_NATIVE_QUERY_H

#include <__meta/native.h>

#if defined(__cpp_impl_token_injection) && __has_include(<string>) &&          \
    __has_include(<vector>) && __has_include(<compare>)

#include <compare>
#include <exception>
#include <string>
#include <string_view>
#include <vector>
#include <limits>
#include <type_traits>
#include <cstdlib>

// The process id, for __find_host: declared here rather than by including
// <unistd.h> / <process.h>, which would put the POSIX (or CRT) names into
// every translation unit that includes <meta>. The declarations match the C
// libraries' own (pid_t is int on these platforms).
#if defined(_WIN32)
extern "C" int __cdecl _getpid(void);
extern "C" __declspec(dllimport) unsigned long __stdcall
GetEnvironmentVariableA(const char *, char *, unsigned long);
#elif defined(__GLIBC__)
extern "C" int getpid(void) noexcept;
#else
extern "C" int getpid(void);
#endif

namespace std {
namespace meta {

enum class class_key; // token-reflections.h

// ---- program side: the answer to a query --------------------------------

/// A handle of the running native call for __v (8 bytes: generation in the
/// high half, index in the low half).
template <class _Tp> consteval wire_data __native_handle_of(const _Tp &__v) {
  using wire_data = __lazy_t<_Tp, ::std::meta::wire_data>;
  const char *__p = __builtin_ti_native(8, __v);
  return wire_data(__wire_get8(__p, __p + 8));
}

template <class _Tp>
concept __native_text_like = is_convertible_v<const _Tp &, ::std::string_view>;
template <class _Tp>
concept __native_u8text_like =
    is_convertible_v<const _Tp &, ::std::u8string_view>;
template <class _Tp>
concept __native_info_range = requires(const _Tp &__r) {
  { *::std::begin(__r) } -> convertible_to<info>;
  ::std::end(__r);
} && !is_same_v<_Tp, info>;

template <class _Tp> consteval wire_data __native_encode(const _Tp &__v) {
  using wire_data = __lazy_t<_Tp, ::std::meta::wire_data>;
  if constexpr (is_same_v<_Tp, info>)
    return wire_data::list({wire_data(::std::string_view("h")),
                            __native_handle_of<__lazy_t<_Tp, info>>(__v)});
  else if constexpr (is_same_v<_Tp, access_context>)
    return wire_data::list({wire_data(::std::string_view("a")),
                            __native_handle_of<__lazy_t<_Tp, info>>(__v.scope()),
                            __native_handle_of<__lazy_t<_Tp, info>>(__v.designating_class())});
  else if constexpr (is_same_v<_Tp, bool>)
    return wire_data::list({wire_data(::std::string_view("u")),
                            wire_data(static_cast<unsigned long long>(__v))});
  else if constexpr (is_enum_v<_Tp>)
    return wire_data::list(
        {wire_data(::std::string_view("i")),
         wire_data(static_cast<long long>(__v))});
  else if constexpr (is_integral_v<_Tp> && is_unsigned_v<_Tp>)
    return wire_data::list({wire_data(::std::string_view("u")),
                            wire_data(static_cast<unsigned long long>(__v))});
  else if constexpr (is_integral_v<_Tp>)
    return wire_data::list({wire_data(::std::string_view("i")),
                            wire_data(static_cast<long long>(__v))});
  else if constexpr (__native_text_like<_Tp>)
    return wire_data::list({wire_data(::std::string_view("s")),
                            wire_data(::std::string_view(__v))});
  else if constexpr (__native_u8text_like<_Tp>) {
    ::std::u8string_view __u(__v);
    ::std::string __s(__u.begin(), __u.end());
    return wire_data::list(
        {wire_data(::std::string_view("s")), wire_data(::std::string_view(__s))});
  } else if constexpr (is_same_v<_Tp, member_offset>)
    return wire_data::list({wire_data(::std::string_view("m")),
                            wire_data(static_cast<long long>(__v.bytes)),
                            wire_data(static_cast<long long>(__v.bits))});
  else if constexpr (is_same_v<_Tp, strong_ordering>)
    return wire_data::list(
        {wire_data(::std::string_view("i")),
         wire_data(static_cast<long long>(__v < 0 ? -1 : __v > 0 ? 1 : 0))});
  else if constexpr (requires {
                       __v.file_name();
                       __v.line();
                       __v.column();
                       __v.function_name();
                     })
    return wire_data::list(
        {wire_data(::std::string_view("c")),
         wire_data(::std::string_view(__v.file_name())),
         wire_data(static_cast<unsigned long long>(__v.line())),
         wire_data(static_cast<unsigned long long>(__v.column())),
         wire_data(::std::string_view(__v.function_name()))});
  else if constexpr (__native_info_range<_Tp>) {
    ::std::vector<wire_data> __l;
    for (info __r : __v)
      __l.push_back(__native_handle_of<__lazy_t<_Tp, info>>(__r));
    return wire_data::list({wire_data(::std::string_view("l")),
                            wire_data::list(__l)});
  } else if constexpr (is_same_v<_Tp, token_sequence>)
    return wire_data::list({wire_data(::std::string_view("q")),
                            __native_handle_of<__lazy_t<_Tp, info>>(__v.__info())});
  else if constexpr (is_same_v<_Tp, token>)
    return wire_data::list({wire_data(::std::string_view("k")),
                            __native_handle_of<__lazy_t<_Tp, info>>(__v.__info())});
  else if constexpr (is_same_v<_Tp, __token_text>)
    return wire_data::list({wire_data(::std::string_view("s")),
                            wire_data(::std::string_view(__v.data(),
                                                         __v.size()))});
  else if constexpr (is_same_v<_Tp, vector<pair<info, token_sequence>>>) {
    ::std::vector<wire_data> __l;
    for (const auto &__e : __v)
      __l.push_back(wire_data::list({__native_handle_of<__lazy_t<_Tp, info>>(__e.first),
                                     __native_handle_of<__lazy_t<_Tp, info>>(__e.second.__info())}));
    return wire_data::list({wire_data(::std::string_view("P")),
                            wire_data::list(__l)});
  } else if constexpr (is_same_v<_Tp, vector<pair<string_view, string_view>>>) {
    ::std::vector<wire_data> __l;
    for (const auto &__e : __v)
      __l.push_back(wire_data::list({wire_data(__e.first), wire_data(__e.second)}));
    return wire_data::list({wire_data(::std::string_view("T")),
                            wire_data::list(__l)});
  } else if constexpr (is_same_v<_Tp, vector<token_sequence>>) {
    ::std::vector<wire_data> __l;
    for (const token_sequence &__s : __v)
      __l.push_back(__native_handle_of<__lazy_t<_Tp, info>>(__s.__info()));
    return wire_data::list({wire_data(::std::string_view("Q")),
                            wire_data::list(__l)});
  } else {
    static_assert(is_same_v<_Tp, void>,
                  "std::meta::native: a result of this type is not sent to "
                  "native code");
    return wire_data(0);
  }
}

/// Evaluated by the compiler: hands over the encoded result of a query.
template <class _Tp> consteval bool __native_answer(const _Tp &__v) {
  using wire_data = __lazy_t<_Tp, ::std::meta::wire_data>;
  wire_data __a = wire_data::list({wire_data(0), __native_encode(__v)});
  __builtin_ti_native(7, __a.__address(), __a.__length());
  return true;
}
/// The same for extract<T>: the value as wire<T> writes it.
template <class _Tp> consteval bool __native_answer_wire(const _Tp &__v) {
  using wire_data = __lazy_t<_Tp, ::std::meta::wire_data>;
  wire_data __a = wire_data::list({wire_data(0), wire<_Tp>::to(__v)});
  __builtin_ti_native(7, __a.__address(), __a.__length());
  return true;
}
/// The same for a query whose std::meta function returns nothing.
template <class _Dp = void> consteval bool __native_answer_void() {
  using wire_data = __lazy_t<_Dp, ::std::meta::wire_data>;
  wire_data __a = wire_data::list(
      {wire_data(0), wire_data::list({wire_data(::std::string_view("v"))})});
  __builtin_ti_native(7, __a.__address(), __a.__length());
  return true;
}

/// An empty range of reflections, as an argument of a query.
struct __native_no_infos {
  constexpr const info *begin() const noexcept { return nullptr; }
  constexpr const info *end() const noexcept { return nullptr; }
};

/// A reflection crosses as a handle of the native call (4.4): the program
/// passes ^^T, native code gets a std::meta::native::info.
template <class _Tp>
  requires same_as<_Tp, info>
struct wire<_Tp> {
  static consteval __lazy_t<_Tp, wire_data> to(info __r) {
    const char *__p = __builtin_ti_native(9, __r);
    return __lazy_t<_Tp, wire_data>(__wire_get8(__p, __p + 8));
  }
  static consteval info from(const __lazy_t<_Tp, wire_data> &__d) {
    return __builtin_ti_native_type(1, __d.template as<unsigned long long>());
  }
};
// The native code has native::info where the program has info (4.4): a
// reflection crosses both ways (wire<info> has to and from), so this is not
// translate_wire (only for types without from, 4.2), but the same spelling
// mechanism.
template <> struct __native_translation<info> {
  using type = native::info;
};
template <class _Tp>
  requires same_as<_Tp, native::info>
struct wire<_Tp> {
  static constexpr __lazy_t<_Tp, wire_data> to(native::info __r) {
    return __lazy_t<_Tp, wire_data>(__r.__handle());
  }
  static constexpr native::info from(const __lazy_t<_Tp, wire_data> &__d) {
    return native::info(__d.template as<unsigned long long>(), 0);
  }
};

// ---- program side: token sequences in native code (4.4) -----------------
// A native::token_sequence or native::token is a handle of the reflection
// that the program's token_sequence or token holds. The compiler rebuilds
// an argument of kind "q" (a sequence) or "k" (a token) with the functions
// below, and calls these helpers for the operations that are members or
// operators in the program.

consteval token_sequence __native_tokens_of(info __r) {
  return __r == info() ? token_sequence() : token_sequence(__token_tag(), __r);
}
consteval token __native_token_of(info __r) {
  // info{} (native code's token past the end, gtl::token_cursor): the end of
  // an empty token_sequence.
  return token(__token_tag(), __r == info() ? token_sequence().__info() : __r);
}
consteval __SIZE_TYPE__ __native_tokens_size(const token_sequence &__s) {
  return __s.size();
}
consteval token __native_tokens_at(const token_sequence &__s,
                                   unsigned long long __i) {
  return __s[__i];
}
consteval token __native_tokens_front(const token_sequence &__s) {
  return __s.front();
}
consteval token __native_tokens_back(const token_sequence &__s) {
  return __s.back();
}
consteval token_sequence __native_tokens_subseq(const token_sequence &__s,
                                                unsigned long long __pos,
                                                unsigned long long __n) {
  return __s.subseq(__pos, __n);
}
consteval token_sequence __native_tokens_plus(const token_sequence &__a,
                                              const token_sequence &__b) {
  return __a + __b;
}
consteval token_sequence __native_tokens_plus_token(const token_sequence &__a,
                                                    token __t) {
  return __a + __t;
}
consteval token_sequence __native_token_plus_tokens(token __t,
                                                    const token_sequence &__s) {
  return __t + __s;
}
consteval bool __native_tokens_eq(const token_sequence &__a,
                                  const token_sequence &__b) {
  return __a == __b;
}
consteval bool __native_tokens_eq_token(const token_sequence &__s, token __t) {
  return __s == __t;
}
consteval bool __native_token_eq(token __a, token __b) { return __a == __b; }
consteval vector<token_sequence> __native_split_commas(const token_sequence &__s,
                                                       bool __angles) {
  return split_commas(__s, split_options{__angles});
}
/// reflect_constant(v) and reflect_constant_array(r) from native code: the
/// value crosses as wire<_Tp> writes it (the compiler names _Tp).
template <class _Tp, __SIZE_TYPE__ _Np>
consteval info __native_reflect_constant(const char (&__b)[_Np]) {
  using wire_data = __lazy_t<_Tp, ::std::meta::wire_data>;
  const char *__p = __b;
  return reflect_constant(wire<_Tp>::from(wire_data::__parse(__p, __b + _Np - 1)));
}
template <class _Vp, __SIZE_TYPE__ _Np>
consteval info __native_reflect_constant_array(const char (&__b)[_Np]) {
  using wire_data = __lazy_t<_Vp, ::std::meta::wire_data>;
  const char *__p = __b;
  return reflect_constant_array(
      wire<_Vp>::from(wire_data::__parse(__p, __b + _Np - 1)));
}
consteval token_sequence __native_access_specifier(long long __k) {
  return access_specifier(static_cast<access_kind>(__k));
}
consteval auto __native_symbol_of_operator(long long __o) {
  return symbol_of(static_cast<operators>(__o));
}
consteval auto __native_u8symbol_of_operator(long long __o) {
  return u8symbol_of(static_cast<operators>(__o));
}
consteval auto __native_symbol_of_punctuator(long long __p) {
  return symbol_of(static_cast<punctuator>(__p));
}

// ---- program side: operations on one token for <gtl/tokens> ------------
// Here rather than in gtl/tokens so that native code reaches them through
// queries (17.1: the gtl helpers take native tokens too).

/// gtl::spelling_of: the spelling of the token __t as written.
consteval __token_text __token_spelling(token __t) {
  return __token_text(__builtin_ti_token_text(5, __t.__info()));
}
/// The change of bracket depth at the token __t: +1 for an opening bracket,
/// -1 for a closing one, 0 for others (also as digraphs).
consteval int __token_bracket_step(token __t) {
  long __p = __builtin_ti_token_query(3, __t.__info());
  if (__p < 0)
    return 0;
  switch (static_cast<punctuator>(__p)) {
  case punctuator::left_paren:
  case punctuator::left_square:
  case punctuator::left_brace:
    return 1;
  case punctuator::right_paren:
  case punctuator::right_square:
  case punctuator::right_brace:
    return -1;
  default:
    return 0;
  }
}

/// The characters by which gtl matches the punctuator token __t (17.1): its
/// primary spelling, so a digraph as the punctuator it is (<: as [); empty
/// for any other token and for an alternative token spelled with letters
/// (`and`), which is matched as a whole.
consteval __token_text __token_punct_chars(token __t) {
  long __p = __builtin_ti_token_query(3, __t.__info());
  if (__p < 0)
    return __token_text("");
  __token_text __w = __token_spelling(__t);
  if (__w.empty() || (__w[0] >= 'a' && __w[0] <= 'z') ||
      (__w[0] >= 'A' && __w[0] <= 'Z') || __w[0] == '_')
    return __token_text("");
  return symbol_of(static_cast<punctuator>(__p));
}

/// Whether the integral value __v fits the integral type _Tp.
template <class _Tp, class _Up> consteval bool __fits_integral(_Up __v) {
  if constexpr (::std::is_same_v<_Tp, bool>) {
    return __v == _Up(0) || __v == _Up(1);
  } else if constexpr (::std::is_same_v<_Up, bool> ||
                       !::std::numeric_limits<_Up>::is_signed) {
    return static_cast<unsigned long long>(__v) <=
           static_cast<unsigned long long>((::std::numeric_limits<_Tp>::max)());
  } else {
    long long __s = __v;
    if (__s < 0)
      return ::std::numeric_limits<_Tp>::is_signed &&
             __s >= static_cast<long long>((::std::numeric_limits<_Tp>::min)());
    return static_cast<unsigned long long>(__s) <=
           static_cast<unsigned long long>((::std::numeric_limits<_Tp>::max)());
  }
}

/// The value __v (of the literal's type _Up) as a _Tp, if it fits.
template <class _Tp, class _Up> consteval _Tp __literal_as(info __v) {
  _Up __u = extract<_Up>(__v);
  if constexpr (::std::is_floating_point_v<_Tp>) {
    if constexpr (::std::is_floating_point_v<_Up>) {
      // A value out of the range of _Tp does not fit; rounding does.
      if (__u == __u && __u - __u == __u - __u) {
        long double __l = __u;
        if (__l > (::std::numeric_limits<_Tp>::max)() ||
            __l < -(::std::numeric_limits<_Tp>::max)())
          __token_error(
              "literal_value: the value does not fit the type");
      }
    }
    return static_cast<_Tp>(__u);
  } else {
    if constexpr (::std::is_floating_point_v<_Up>) {
      __token_error(
          "literal_value: a floating value does not fit an integral type");
    } else {
      if (!__fits_integral<_Tp>(__u))
        __token_error(
            "literal_value: the value does not fit the type");
      return static_cast<_Tp>(__u);
    }
  }
}

/// gtl::literal_value: the value of the literal token __t: _Tp integral, floating, bool, char
/// (or another character type) or ::std::string (a string literal,
/// unescaped). A token that is not such a literal, or a value that does not
/// fit _Tp, is an error (an exception).
template <class _Tp> consteval _Tp __token_literal_value(token __t) {
  if constexpr (::std::is_same_v<_Tp, ::std::string>) {
    long __n = __builtin_ti_token_query(7, __t.__info());
    if (__n < 0)
      __token_error(
          "literal_value: the token is not an ordinary or UTF-8 string "
          "literal");
    return ::std::string(__builtin_ti_token_text(6, __t.__info()),
                       static_cast<::std::size_t>(__n));
  } else {
    static_assert(::std::is_arithmetic_v<_Tp>,
                  "literal_value: the type is not integral, floating, "
                  "bool, a character type or ::std::string");
    // Throws if __t is not a literal.
    info __v = __builtin_ti_token_seq(13, __t.__info());
    info __ty = type_of(__v);
#define __GTL_LITERAL_TYPE(_Up)                                                \
  if (__ty == ^^_Up)                                                           \
    return __literal_as<_Tp, _Up>(__v);
    __GTL_LITERAL_TYPE(bool)
    __GTL_LITERAL_TYPE(char)
    __GTL_LITERAL_TYPE(signed char)
    __GTL_LITERAL_TYPE(unsigned char)
    __GTL_LITERAL_TYPE(wchar_t)
    __GTL_LITERAL_TYPE(char8_t)
    __GTL_LITERAL_TYPE(char16_t)
    __GTL_LITERAL_TYPE(char32_t)
    __GTL_LITERAL_TYPE(short)
    __GTL_LITERAL_TYPE(unsigned short)
    __GTL_LITERAL_TYPE(int)
    __GTL_LITERAL_TYPE(unsigned int)
    __GTL_LITERAL_TYPE(long)
    __GTL_LITERAL_TYPE(unsigned long)
    __GTL_LITERAL_TYPE(long long)
    __GTL_LITERAL_TYPE(unsigned long long)
    __GTL_LITERAL_TYPE(float)
    __GTL_LITERAL_TYPE(double)
    __GTL_LITERAL_TYPE(long double)
#undef __GTL_LITERAL_TYPE
    __token_error(
        "literal_value: the literal's type is not an arithmetic type");
  }
}

// ---- new in 4.4, in std::meta and in std::meta::native ------------------

/// What the name \p __name means at \p __scope, looked up as if written
/// there (a qualified name as written): the null reflection if nothing is
/// found; throws if the result is not one entity.
consteval info lookup(info __scope, string_view __name) {
  if (const char *__e =
          __builtin_ti_native(10, __scope, __name.data(), __name.size()))
    __library_error(__e);
  return __builtin_ti_native_type(3, __scope, __name.data(), __name.size());
}
/// This compilation read the file \p __path: it goes to the dependency
/// output (-MD). A relative path is relative to the directory of the source
/// file of the call.
consteval void depends_on(string_view __path) {
  (void)__builtin_ti_native(11, __path.data(), __path.size());
}
/// An error located in the file \p __path at \p __line and \p __column
/// (1-based; a relative path as for depends_on): the program is ill-formed,
/// the evaluation goes on.
consteval void error_in_file(string_view __path, int __line, int __column,
                             string_view __msg) {
  (void)__builtin_ti_native(12, __path.data(), __path.size(), __line,
                            __column, __msg.data(), __msg.size());
}
/// An error at the declaration \p __r reflects (at the call if it has no
/// place): the program is ill-formed, the evaluation goes on.
consteval void error_at(info __r, string_view __msg) {
  (void)__builtin_ti_native(13, __r, __msg.data(), __msg.size());
}

// ---- native side --------------------------------------------------------

namespace native {

// The native side is instantiated only by native code: its functions are
// templates whose bodies depend on a template parameter (see wire.h).

class access_context {
  info __scope_, __designating_class_;

public:
  access_context() = delete;
  constexpr access_context(info __s, info __d, int) noexcept
      : __scope_(__s), __designating_class_(__d) {}
  info scope() const noexcept { return __scope_; }
  info designating_class() const noexcept { return __designating_class_; }
  /// The place of the native call.
  template <class _Dp = void> static access_context current();
  template <class _Dp = void> static access_context unprivileged();
  static access_context unchecked() noexcept {
    return access_context(info(), info(), 0);
  }
  template <class _Dp = void> access_context via(info __cls) const;
};

/// source_location_of(r).
struct source_location {
  ::std::string __file, __function;
  unsigned __line = 0, __column = 0;
  const char *file_name() const noexcept { return __file.c_str(); }
  const char *function_name() const noexcept { return __function.c_str(); }
  unsigned line() const noexcept { return __line; }
  unsigned column() const noexcept { return __column; }
};

using ::std::meta::member_offset;
using ::std::meta::operators;

using __host_fn = int (*)(const char *, unsigned long long, char **,
                          unsigned long long *);
using __host_free_fn = void (*)(char *);

/// The host the compiler installed in this process: the environment
/// variable GCPP_NATIVE_HOST holds "<process id>:<address of a function that
/// gives the host's functions>" (an inherited value names another process).
template <class = void> bool __find_host(__host_fn &__f, __host_free_fn &__free) {
  using __get_fn = void (*)(__host_fn *, __host_free_fn *);
#if defined(_WIN32)
  // The process environment itself, not the C runtime's copy: a native
  // library built with another runtime than the compiler's (a debug /MDd
  // build) took its copy when it was loaded, before the compiler set this.
  char __buf[64];
  unsigned long __len =
      ::GetEnvironmentVariableA("GCPP_NATIVE_HOST", __buf, sizeof __buf);
  if (__len == 0 || __len >= sizeof __buf)
    return false;
  const char *__e = __buf;
#else
  const char *__e = ::std::getenv("GCPP_NATIVE_HOST");
  if (!__e)
    return false;
#endif
  char *__end = nullptr;
  unsigned long long __pid = ::std::strtoull(__e, &__end, 10);
#if defined(_WIN32)
  if (__pid != static_cast<unsigned long long>(::_getpid()))
#else
  if (__pid != static_cast<unsigned long long>(::getpid()))
#endif
    return false;
  if (!__end || *__end != ':')
    return false;
  unsigned long long __addr = ::std::strtoull(__end + 1, nullptr, 16);
  __get_fn __get = reinterpret_cast<__get_fn>(static_cast<__UINTPTR_TYPE__>(__addr));
  if (!__get)
    return false;
  __get(&__f, &__free);
  return __f && __free;
}

/// Sends a query; returns the answer's value (its first element is the
/// kind), or throws native::exception.
template <class _Dp = void>
wire_data __ask(const __lazy_t<_Dp, wire_data> &__query) {
  using wire_data = __lazy_t<_Dp, ::std::meta::wire_data>;
  static __host_fn __host = nullptr;
  static __host_free_fn __host_free = nullptr;
  if (!__host && !__find_host(__host, __host_free))
    throw exception("std::meta::native: not called from the compiler (no "
                    "native call is running)");
  __lazy_t<_Dp, ::std::string> __qin;
  __query.__serialize(__qin);
  char *__qout = nullptr;
  unsigned long long __n = 0;
  int __status = __host(__qin.data(), __qin.size(), &__qout, &__n);
  __lazy_t<_Dp, ::std::string> __res(__qout ? __qout : "", __qout ? __n : 0);
  if (__qout)
    __host_free(__qout);
  if (__status != 0)
    throw exception(__res);
  const char *__p = __res.data();
  __lazy_t<_Dp, wire_data> __a = wire_data::__parse(__p, __p + __res.size());
  if (__a[0].template as<long long>() != 0)
    throw exception(__a[1].template as<::std::string>());
  return __a[1];
}

// Arguments, encoded by their type.
template <class _Dp = void> wire_data __arg(info __r) {
  using wire_data = __lazy_t<_Dp, ::std::meta::wire_data>;
  return wire_data::list(
      {wire_data(::std::string_view("h")), wire_data(__r.__handle())});
}
template <class _Dp = void> wire_data __arg(const access_context &__c) {
  using wire_data = __lazy_t<_Dp, ::std::meta::wire_data>;
  return wire_data::list({wire_data(::std::string_view("a")),
                          wire_data(__c.scope().__handle()),
                          wire_data(__c.designating_class().__handle())});
}
template <class _Dp = void> wire_data __arg(bool __b) {
  using wire_data = __lazy_t<_Dp, ::std::meta::wire_data>;
  return wire_data::list({wire_data(::std::string_view("u")),
                          wire_data(static_cast<unsigned long long>(__b))});
}
template <class _Dp = void> wire_data __arg(::std::string_view __s) {
  using wire_data = __lazy_t<_Dp, ::std::meta::wire_data>;
  return wire_data::list(
      {wire_data(::std::string_view("s")), wire_data(__s)});
}
template <class _Dp = void> wire_data __arg(const char *__s) {
  using wire_data = __lazy_t<_Dp, ::std::meta::wire_data>;
  return __arg(::std::string_view(__s));
}
template <class _Dp = void> wire_data __arg(const ::std::string &__s) {
  using wire_data = __lazy_t<_Dp, ::std::meta::wire_data>;
  return __arg(::std::string_view(__s));
}
template <class _Tp>
  requires(is_integral_v<_Tp> && !is_same_v<_Tp, bool>) || is_enum_v<_Tp>
wire_data __arg(_Tp __v) {
  using wire_data = __lazy_t<_Tp, ::std::meta::wire_data>;
  // A character piece of tokenize, id or str_lit: text, not a number.
  if constexpr (is_same_v<_Tp, char>)
    return __arg(::std::string_view(&__v, 1));
  else if constexpr (is_unsigned_v<_Tp>)
    return wire_data::list({wire_data(::std::string_view("u")),
                            wire_data(static_cast<unsigned long long>(__v))});
  else
    return wire_data::list({wire_data(::std::string_view("i")),
                            wire_data(static_cast<long long>(__v))});
}
template <class _Rg>
  requires requires(const _Rg &__r) {
    { *::std::begin(__r) } -> convertible_to<info>;
    ::std::end(__r);
  }
wire_data __arg(const _Rg &__r) {
  using wire_data = __lazy_t<_Rg, ::std::meta::wire_data>;
  ::std::vector<wire_data> __l;
  for (info __i : __r)
    __l.push_back(wire_data(__i.__handle()));
  return wire_data::list(
      {wire_data(::std::string_view("l")), wire_data::list(__l)});
}

/// The answer's value as the result kind of the table.
template <class _W> info __result_info(const _W &__v) {
  return info(__v[1].template as<unsigned long long>(), 0);
}
template <class _W> bool __result_bool(const _W &__v) {
  return __v[1].template as<unsigned long long>() != 0;
}
template <class _W> ::std::size_t __result_size(const _W &__v) {
  return __v[1].template as<::std::size_t>();
}
template <class _W> ::std::string __result_text(const _W &__v) {
  return __v[1].template as<::std::string>();
}
template <class _W> ::std::vector<info> __result_infos(const _W &__v) {
  auto __l = __v[1];
  __lazy_t<_W, ::std::vector<info>> __r;
  for (::std::size_t __i = 0, __n = __l.size(); __i != __n; ++__i)
    __r.push_back(info(__l[__i].template as<unsigned long long>(), 0));
  return __r;
}
template <class _W> access_context __result_access(const _W &__v) {
  return access_context(info(__v[1].template as<unsigned long long>(), 0),
                        info(__v[2].template as<unsigned long long>(), 0), 0);
}
template <class _W> member_offset __result_offset(const _W &__v) {
  return member_offset{__v[1].template as<__PTRDIFF_TYPE__>(),
                       __v[2].template as<__PTRDIFF_TYPE__>()};
}
template <class _W> source_location __result_location(const _W &__v) {
  source_location __l;
  __l.__file = __v[1].template as<::std::string>();
  __l.__line = __v[2].template as<unsigned>();
  __l.__column = __v[3].template as<unsigned>();
  __l.__function = __v[4].template as<::std::string>();
  return __l;
}
template <class _W> operators __result_operator(const _W &__v) {
  return static_cast<operators>(__v[1].template as<long long>());
}
template <class _W> strong_ordering __result_ordering(const _W &__v) {
  long long __o = __v[1].template as<long long>();
  return __o < 0 ? strong_ordering::less
                 : __o > 0 ? strong_ordering::greater
                           : strong_ordering::equal;
}

template <class... _Args>
wire_data __query(::std::string_view __name, const _Args &...__a) {
  using wire_data = __lazy_t<void(const _Args &...), ::std::meta::wire_data>;
  return __ask(wire_data::list({wire_data(__name), __arg(__a)...}));
}
// A function of native code whose argument is a std::meta enumeration
// (operators, punctuator, access_kind): argument-dependent lookup also finds
// the std::meta function of that name, a template like it; the constraint
// makes the native one the better candidate.
template <class _Dp>
concept __native_preferred = true;

template <class _Dp, class... _Args>
__lazy_t<_Dp, wire_data> __lquery(::std::string_view __name,
                                  const _Args &...__a) {
  return __query(__name, __a...);
}

// ---- values by language category (4.4) ---------------------------------
// extract, reflect_constant and reflect_constant_array read and build a value
// by what the language says about its type, as the compiler does
// (SemaNativeQuery.cpp, LibraryValues): scalars, enumerations, info, token
// sequences, arrays, and classes whose bases and non-static data members
// are all public and none mutable: the list of the bases, then the members,
// in order.

class token_sequence;

consteval bool __by_category(::std::meta::info __t) {
  namespace __m = ::std::meta;
  __t = __m::remove_cv(__m::dealias(__t));
  if (__m::is_arithmetic_type(__t) || __m::is_enum_type(__t) ||
      __t == ^^info || __t == ^^token_sequence)
    return true;
  if (__m::is_array_type(__t))
    return __m::extent(__t) != 0 &&
           __by_category(__m::remove_extent(__t));
  if (!__m::is_class_type(__t) || __m::is_union_type(__t))
    return false;
  auto __ctx = __m::access_context::unchecked();
  for (__m::info __b : __m::bases_of(__t, __ctx))
    if (!__m::is_public(__b) || __m::is_virtual(__b) ||
        !__by_category(__m::type_of(__b)))
      return false;
  for (__m::info __d : __m::nonstatic_data_members_of(__t, __ctx))
    if (!__m::is_public(__d) || __m::is_mutable_member(__d) ||
        !__by_category(__m::type_of(__d)))
      return false;
  return true;
}
template <class _Tp>
concept __category = __by_category(^^_Tp);

template <__category _Tp> wire_data __category_to(const _Tp &__v) {
  using wire_data = __lazy_t<_Tp, ::std::meta::wire_data>;
  if constexpr (is_arithmetic_v<_Tp>) {
    return wire_data(__v);
  } else if constexpr (is_enum_v<_Tp>) {
    return wire_data(static_cast<underlying_type_t<_Tp>>(__v));
  } else if constexpr (is_same_v<_Tp, info>) {
    return wire_data(__v.__handle());
  } else if constexpr (is_same_v<_Tp, token_sequence>) {
    return wire_data(__v.__info().__handle());
  } else if constexpr (is_array_v<_Tp>) {
    if constexpr (__wire_packable<remove_extent_t<_Tp>> &&
                  !is_floating_point_v<remove_extent_t<_Tp>>) {
      return wire_data::__packed(__v + 0, extent_v<_Tp>);
    } else {
      ::std::vector<wire_data> __l;
      for (const auto &__x : __v)
        __l.push_back(__category_to(__x));
      return wire_data::list(__l);
    }
  } else {
    constexpr auto __ctx = ::std::meta::access_context::unchecked();
    ::std::vector<wire_data> __l;
    template for (constexpr ::std::meta::info __b : ::std::define_static_array(
                      ::std::meta::bases_of(^^_Tp, __ctx)))
      __l.push_back(__category_to(
          static_cast<const typename[:::std::meta::type_of(__b):] &>(__v)));
    template for (constexpr ::std::meta::info __d : ::std::define_static_array(
                      ::std::meta::nonstatic_data_members_of(^^_Tp, __ctx)))
      __l.push_back(__category_to(__v.[:__d:]));
    return wire_data::list(__l);
  }
}

template <__category _Tp>
void __category_assign(_Tp &__x, const __lazy_t<_Tp, wire_data> &__d) {
  if constexpr (is_arithmetic_v<_Tp>) {
    __x = __d.template as<_Tp>();
  } else if constexpr (is_enum_v<_Tp>) {
    __x = static_cast<_Tp>(__d.template as<underlying_type_t<_Tp>>());
  } else if constexpr (is_same_v<_Tp, info>) {
    __x = info(__d.template as<unsigned long long>(), 0);
  } else if constexpr (is_same_v<_Tp, token_sequence>) {
    __x = _Tp(info(__d.template as<unsigned long long>(), 0), 0);
  } else if constexpr (is_array_v<_Tp>) {
    __wire_check_size<_Tp>(__d, extent_v<_Tp>);
    for (::std::size_t __i = 0; __i != extent_v<_Tp>; ++__i)
      __category_assign(__x[__i], __d[__i]);
  } else {
    constexpr auto __ctx = ::std::meta::access_context::unchecked();
    constexpr ::std::size_t __n =
        ::std::meta::bases_of(^^_Tp, __ctx).size() +
        ::std::meta::nonstatic_data_members_of(^^_Tp, __ctx).size();
    __wire_check_size<_Tp>(__d, __n);
    ::std::size_t __i = 0;
    template for (constexpr ::std::meta::info __b : ::std::define_static_array(
                      ::std::meta::bases_of(^^_Tp, __ctx)))
      __category_assign(
          static_cast<typename[:::std::meta::type_of(__b):] &>(__x),
          __d[__i++]);
    template for (constexpr ::std::meta::info __m : ::std::define_static_array(
                      ::std::meta::nonstatic_data_members_of(^^_Tp, __ctx)))
      __category_assign(__x.[:__m:], __d[__i++]);
  }
}
/// A value built member by member: value-initialized, then each member
/// assigned.
template <__category _Tp> _Tp __category_from(const __lazy_t<_Tp, wire_data> &__d) {
  _Tp __x{};
  __category_assign(__x, __d);
  return __x;
}

/// The value of the constant, variable or enumerator \p __r reflects, as a
/// _Tp.
template <class _Tp> _Tp extract(info __r) {
  static constexpr const char *__name =
      __builtin_ti_native_ref(3, (_Tp *)nullptr);
  if constexpr (__category<_Tp>)
    return __category_from<_Tp>(__lquery<_Tp>("extract", __name, __r));
  else
    return wire<_Tp>::from(__lquery<_Tp>("extract", __name, __r));
}

// ---- token sequences in native code (4.4) -------------------------------

class token;
class token_sequence;
template <class _Dp = void> wire_data __arg(const token &__t);
template <class _Dp = void> wire_data __arg(const token_sequence &__s);

/// A token in native code (4.4), valid only during the native call that
/// obtained it: a handle of the program's token.
class token {
  info __r_;

public:
  constexpr explicit token(info __r, int) noexcept : __r_(__r) {}
  constexpr info __info() const noexcept { return __r_; }
};

/// A token sequence in native code (4.4), valid only during the native call
/// that obtained it; token_sequence{} is the empty sequence. The operations
/// are those of std::meta::token_sequence, answered by the compiler.
class token_sequence {
  info __r_;

public:
  using value_type = token;
  using size_type = ::std::size_t;
  using difference_type = ::std::ptrdiff_t;
  static constexpr size_type npos = static_cast<size_type>(-1);

  /// A random access iterator whose elements are tokens, returned by value.
  class iterator {
    info __s_;
    difference_type __i_ = 0;

  public:
    using iterator_concept = ::std::random_access_iterator_tag;
    using iterator_category = ::std::random_access_iterator_tag;
    using value_type = token;
    using difference_type = token_sequence::difference_type;
    using reference = token;
    using pointer = void;

    constexpr iterator() noexcept = default;
    constexpr iterator(info __s, difference_type __i) noexcept
        : __s_(__s), __i_(__i) {}

    template <class _Dp = void> token operator*() const {
      return token_sequence(__s_, 0).template operator[]<_Dp>(
          static_cast<size_type>(__i_));
    }
    template <class _Dp = void> token operator[](difference_type __n) const {
      return (*this + __n).template operator*<_Dp>();
    }
    iterator &operator++() noexcept { ++__i_; return *this; }
    iterator operator++(int) noexcept { iterator __t = *this; ++__i_; return __t; }
    iterator &operator--() noexcept { --__i_; return *this; }
    iterator operator--(int) noexcept { iterator __t = *this; --__i_; return __t; }
    iterator &operator+=(difference_type __n) noexcept { __i_ += __n; return *this; }
    iterator &operator-=(difference_type __n) noexcept { __i_ -= __n; return *this; }
    friend iterator operator+(iterator __it, difference_type __n) noexcept {
      return __it += __n;
    }
    friend iterator operator+(difference_type __n, iterator __it) noexcept {
      return __it += __n;
    }
    friend iterator operator-(iterator __it, difference_type __n) noexcept {
      return __it -= __n;
    }
    friend difference_type operator-(iterator __a, iterator __b) noexcept {
      return __a.__i_ - __b.__i_;
    }
    friend bool operator==(iterator __a, iterator __b) noexcept {
      return __a.__i_ == __b.__i_;
    }
    friend auto operator<=>(iterator __a, iterator __b) noexcept {
      return __a.__i_ <=> __b.__i_;
    }
  };
  using const_iterator = iterator;

  constexpr token_sequence() noexcept = default;
  constexpr explicit token_sequence(info __r, int) noexcept : __r_(__r) {}
  template <class _Dp = void> explicit token_sequence(const token &__t);
  constexpr info __info() const noexcept { return __r_; }

  template <class _Dp = void> size_type size() const;
  template <class _Dp = void> bool empty() const {
    return this->template size<_Dp>() == 0;
  }
  iterator begin() const noexcept { return iterator(__r_, 0); }
  template <class _Dp = void> iterator end() const {
    return iterator(__r_,
                    static_cast<difference_type>(this->template size<_Dp>()));
  }
  template <class _Dp = void> token operator[](size_type __i) const;
  template <class _Dp = void> token front() const;
  template <class _Dp = void> token back() const;
  template <class _Dp = void> token_sequence subseq(size_type __pos, size_type __n = npos) const;

  template <class _Dp = void> token_sequence operator+(const token_sequence &__o) const;
  template <class _Dp = void> token_sequence operator+(const token &__t) const;
  template <class _Dp = void> token_sequence &operator+=(const token_sequence &__o) {
    return *this = this->template operator+<_Dp>(__o);
  }
  template <class _Dp = void> token_sequence &operator+=(const token &__t) {
    return *this = this->template operator+<_Dp>(__t);
  }
  template <class _Dp = void> bool operator==(const token_sequence &__o) const;
  template <class _Dp = void> bool operator==(const token &__t) const;
};

template <class _Dp> wire_data __arg(const token &__t) {
  using wire_data = __lazy_t<_Dp, ::std::meta::wire_data>;
  return wire_data::list(
      {wire_data(::std::string_view("k")), wire_data(__t.__info().__handle())});
}
template <class _Dp> wire_data __arg(const token_sequence &__s) {
  using wire_data = __lazy_t<_Dp, ::std::meta::wire_data>;
  return wire_data::list(
      {wire_data(::std::string_view("q")), wire_data(__s.__info().__handle())});
}
template <class _W> token __result_token(const _W &__v) {
  return token(info(__v[1].template as<unsigned long long>(), 0), 0);
}
template <class _W> token_sequence __result_tokens(const _W &__v) {
  return token_sequence(info(__v[1].template as<unsigned long long>(), 0), 0);
}

template <class _Dp = void>
bool operator==(const token &__a, const token &__b) {
  // Equal handles are equal tokens; other tokens may still be equal.
  return __a.__info() == __b.__info() ||
         __result_bool(__lquery<_Dp>("__native_token_eq", __a, __b));
}
template <class _Dp>
token_sequence::token_sequence(const token &__t)
    : token_sequence(token_sequence().template operator+<_Dp>(__t)) {}
template <class _Dp>
token_sequence::size_type token_sequence::size() const {
  if (__r_ == info())
    return 0;
  return __result_size(__lquery<_Dp>("__native_tokens_size", *this));
}
template <class _Dp>
token token_sequence::operator[](size_type __i) const {
  return __result_token(__lquery<_Dp>("__native_tokens_at", *this, __i));
}
template <class _Dp>
token token_sequence::front() const {
  return __result_token(__lquery<_Dp>("__native_tokens_front", *this));
}
template <class _Dp>
token token_sequence::back() const {
  return __result_token(__lquery<_Dp>("__native_tokens_back", *this));
}
template <class _Dp>
token_sequence token_sequence::subseq(size_type __pos,
                                             size_type __n) const {
  return __result_tokens(__lquery<_Dp>("__native_tokens_subseq", *this, __pos, __n));
}
template <class _Dp>
token_sequence token_sequence::operator+(const token_sequence &__o) const {
  return __result_tokens(__lquery<_Dp>("__native_tokens_plus", *this, __o));
}
template <class _Dp>
token_sequence token_sequence::operator+(const token &__t) const {
  return __result_tokens(__lquery<_Dp>("__native_tokens_plus_token", *this, __t));
}
template <class _Dp = void>
token_sequence operator+(const token &__t, const token_sequence &__s) {
  return __result_tokens(__lquery<_Dp>("__native_token_plus_tokens", __t, __s));
}
template <class _Dp>
bool token_sequence::operator==(const token_sequence &__o) const {
  return __r_ == __o.__r_ ||
         __result_bool(__lquery<_Dp>("__native_tokens_eq", *this, __o));
}
template <class _Dp>
bool token_sequence::operator==(const token &__t) const {
  return __result_bool(__lquery<_Dp>("__native_tokens_eq_token", *this, __t));
}

using ::std::meta::punctuator;
using ::std::meta::split_options;
using ::std::meta::token_kind;

/// One identifier token: the pieces (text and integers) concatenated.
template <class... _Ts> token id(const _Ts &...__pieces) {
  return __result_token(__query("id", __pieces...));
}
/// One string literal token holding the pieces concatenated.
template <class... _Ts> token str_lit(const _Ts &...__pieces) {
  return __result_token(__query("str_lit", __pieces...));
}
/// The tokens of the pieces concatenated, lexed once.
template <class... _Ts> token_sequence tokenize(const _Ts &...__pieces) {
  return __result_tokens(__query("tokenize", __pieces...));
}
/// The pieces of \p __s between its top-level commas (1.5).
template <class _Dp = void>
::std::vector<token_sequence> split_commas(const token_sequence &__s,
                                                  split_options __o = {}) {
  auto __v = __lquery<_Dp>("__native_split_commas", __s, __o.angle_brackets);
  auto __l = __v[1];
  __lazy_t<_Dp, ::std::vector<token_sequence>> __r;
  for (::std::size_t __i = 0, __n = __l.size(); __i != __n; ++__i)
    __r.push_back(token_sequence(info(__l[__i].template as<unsigned long long>(), 0), 0));
  return __r;
}
template <class _Dp = void>
::std::string source_text_of(const token_sequence &__s) {
  return __result_text(__lquery<_Dp>("source_text_of", __s));
}
template <class _Dp = void>
::std::string pretty_string_of(const token_sequence &__s) {
  return __result_text(__lquery<_Dp>("pretty_string_of", __s));
}
template <class _Dp = void>
token_kind token_kind_of(const token &__t) {
  return static_cast<token_kind>(
      __lquery<_Dp>("token_kind_of", __t)[1].template as<long long>());
}
template <class _Dp = void>
punctuator punctuator_of(const token &__t) {
  return static_cast<punctuator>(
      __lquery<_Dp>("punctuator_of", __t)[1].template as<long long>());
}
template <class _Dp = void>
  requires(__native_preferred<_Dp>)
::std::string symbol_of(operators __o) {
  return __result_text(__lquery<_Dp>("__native_symbol_of_operator", __o));
}
template <class _Dp = void>
  requires(__native_preferred<_Dp>)
::std::string u8symbol_of(operators __o) {
  return __result_text(__lquery<_Dp>("__native_u8symbol_of_operator", __o));
}
template <class _Dp = void>
  requires(__native_preferred<_Dp>)
::std::string symbol_of(punctuator __p) {
  return __result_text(__lquery<_Dp>("__native_symbol_of_punctuator", __p));
}
template <class _Dp = void>
bool is_entity_token(const token &__t) {
  return __result_bool(__lquery<_Dp>("is_entity_token", __t));
}
template <class _Dp = void>
bool is_value_token(const token &__t) {
  return __result_bool(__lquery<_Dp>("is_value_token", __t));
}
/// Whether __t and the token after it were written with no space between
/// them (1.5).
template <class _Dp = void>
bool is_joint(const token &__t) {
  return __result_bool(__lquery<_Dp>("is_joint", __t));
}
/// The entity an entity token holds.
template <class _Dp = void>
info entity_of(const token &__t) {
  return __result_info(__lquery<_Dp>("entity_of", __t));
}
template <class _Tp>
  requires is_same_v<_Tp, token> || is_same_v<_Tp, token_sequence>
void warning_at(const _Tp &__t, ::std::string_view __msg) {
  (void)__query("warning_at", __t, __msg);
}
template <class _Tp>
  requires is_same_v<_Tp, token> || is_same_v<_Tp, token_sequence>
void note_at(const _Tp &__t, ::std::string_view __msg) {
  (void)__query("note_at", __t, __msg);
}
template <class _Dp = void>
void note_at(const token_sequence &__s) { (void)__lquery<_Dp>("note_at", __s); }

#define __TIN_KIND_info info
#define __TIN_KIND_bool bool
#define __TIN_KIND_size ::std::size_t
#define __TIN_KIND_text ::std::string
#define __TIN_KIND_infos ::std::vector<info>
#define __TIN_KIND_access access_context
#define __TIN_KIND_offset member_offset
#define __TIN_KIND_location source_location
#define __TIN_KIND_operator operators
#define __TIN_KIND_ordering strong_ordering
#define __TIN_KIND_void void
#define __TIN_KIND_tokens token_sequence
#define __TIN_RESULT_info(v) return __result_info(v)
#define __TIN_RESULT_bool(v) return __result_bool(v)
#define __TIN_RESULT_size(v) return __result_size(v)
#define __TIN_RESULT_text(v) return __result_text(v)
#define __TIN_RESULT_infos(v) return __result_infos(v)
#define __TIN_RESULT_access(v) return __result_access(v)
#define __TIN_RESULT_offset(v) return __result_offset(v)
#define __TIN_RESULT_location(v) return __result_location(v)
#define __TIN_RESULT_operator(v) return __result_operator(v)
#define __TIN_RESULT_ordering(v) return __result_ordering(v)
#define __TIN_RESULT_void(v) (void)(v)
#define __TIN_RESULT_tokens(v) return __result_tokens(v)

#define __TIN_NATIVE_QUERY(__name, __kind)                                     \
  template <class... _Args>                                                    \
  __TIN_KIND_##__kind __name(const _Args &...__a) {                            \
    __TIN_RESULT_##__kind(__query(#__name, __a...));                           \
  }
#include <__meta/native_queries.def>
#undef __TIN_NATIVE_QUERY

// Results that the table's kinds do not cover.
template <class _Dp = void>
access_kind current_access() {
  return static_cast<access_kind>(__lquery<_Dp>("current_access")[1].template as<long long>());
}
template <class _Dp = void>
  requires(__native_preferred<_Dp>)
token_sequence access_specifier(access_kind __k) {
  return __result_tokens(__lquery<_Dp>("__native_access_specifier", __k));
}
#if defined(__cpp_impl_token_reflections)
template <class _Dp = void>
class_key class_key_of(info __d) {
  return static_cast<class_key>(__lquery<_Dp>("class_key_of", __d)[1].template as<long long>());
}
/// One entry per mem-initializer of the function-body \p __b: what it
/// initializes and its initializer (1.6).
template <class _Dp = void>
::std::vector<::std::pair<info, token_sequence>>
member_initializers_of(info __b) {
  auto __l = __lquery<_Dp>("member_initializers_of", __b)[1];
  __lazy_t<_Dp, ::std::vector<::std::pair<info, token_sequence>>> __r;
  for (::std::size_t __i = 0, __n = __l.size(); __i != __n; ++__i)
    __r.emplace_back(info(__l[__i][0].template as<unsigned long long>(), 0),
                     token_sequence(info(__l[__i][1].template as<unsigned long long>(), 0), 0));
  return __r;
}
#endif
/// One pair per macro of \p __d: its name and its replacement list (3.9).
template <class _Dp = void>
::std::vector<::std::pair<::std::string, ::std::string>>
preprocessor_definitions(info __d) {
  auto __l = __lquery<_Dp>("preprocessor_definitions", __d)[1];
  __lazy_t<_Dp, ::std::vector<::std::pair<::std::string, ::std::string>>> __r;
  for (::std::size_t __i = 0, __n = __l.size(); __i != __n; ++__i)
    __r.emplace_back(__l[__i][0].template as<::std::string>(),
                     __l[__i][1].template as<::std::string>());
  return __r;
}
/// A reflection of the value \p __v, of a type that crosses.
template <class _Tp> info reflect_constant(const _Tp &__v) {
  static constexpr const char *__name =
      __builtin_ti_native_ref(3, (_Tp *)nullptr);
  ::std::string __b;
  if constexpr (__category<_Tp>)
    __category_to(__v).__serialize(__b);
  else
    wire<_Tp>::to(__v).__serialize(__b);
  return __result_info(__lquery<_Tp>("reflect_constant", __name, __b));
}
/// A reflection of an array holding the elements of \p __r.
template <class _Rg> info reflect_constant_array(const _Rg &__r) {
  using _Vp = ::std::vector<
      ::std::remove_cvref_t<decltype(*::std::begin(__r))>>;
  static constexpr const char *__name =
      __builtin_ti_native_ref(3, (_Vp *)nullptr);
  using _Ep = typename _Vp::value_type;
  ::std::string __b;
  if constexpr (__category<_Ep>) {
    using wire_data = __lazy_t<_Rg, ::std::meta::wire_data>;
    ::std::vector<wire_data> __l;
    for (const auto &__x : __r)
      __l.push_back(__category_to(static_cast<const _Ep &>(__x)));
    wire_data::list(__l).__serialize(__b);
  } else {
    wire<_Vp>::to(_Vp(::std::begin(__r), ::std::end(__r))).__serialize(__b);
  }
  return __result_info(__lquery<_Rg>("reflect_constant_array", __name, __b));
}

template <class _Dp>
access_context access_context::current() {
  return __result_access(__lquery<_Dp>("access_context::current"));
}
template <class _Dp>
access_context access_context::unprivileged() {
  return __result_access(__lquery<_Dp>("access_context::unprivileged"));
}
template <class _Dp>
access_context access_context::via(info __cls) const {
  return __result_access(__lquery<_Dp>(".via", *this, __cls));
}

} // namespace native

// A token sequence crosses as a handle of the native call (4.4), both ways:
// the program passes ^^{ ... }, native code gets a native::token_sequence;
// native code returns one, the program gets a token_sequence it can inject.
template <class _Tp>
  requires same_as<_Tp, token_sequence>
struct wire<_Tp> {
  static consteval __lazy_t<_Tp, wire_data> to(const token_sequence &__s) {
    const char *__p = __builtin_ti_native(9, __s.__info());
    return __lazy_t<_Tp, wire_data>(__wire_get8(__p, __p + 8));
  }
  static consteval token_sequence from(const __lazy_t<_Tp, wire_data> &__d) {
    return __native_tokens_of(
        __builtin_ti_native_type(1, __d.template as<unsigned long long>()));
  }
};
template <> struct __native_translation<token_sequence> {
  using type = native::token_sequence;
};
template <class _Tp>
  requires same_as<_Tp, native::token_sequence>
struct wire<_Tp> {
  static constexpr __lazy_t<_Tp, wire_data> to(const native::token_sequence &__s) {
    return __lazy_t<_Tp, wire_data>(__s.__info().__handle());
  }
  static constexpr native::token_sequence from(const __lazy_t<_Tp, wire_data> &__d) {
    return native::token_sequence(
        native::info(__d.template as<unsigned long long>(), 0), 0);
  }
};
} // namespace meta
} // namespace std

template <> struct std::hash<std::meta::native::info> {
  ::std::size_t operator()(std::meta::native::info __r) const noexcept {
    return ::std::hash<unsigned long long>()(__r.__handle());
  }
};

#endif

#endif // __CLANG_META_NATIVE_QUERY_H
