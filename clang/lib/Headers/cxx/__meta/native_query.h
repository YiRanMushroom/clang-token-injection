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
#include <functional>
#include <string>
#include <string_view>
#include <vector>
#include <cstdlib>

// The process id, for __find_host: declared here rather than by including
// <unistd.h> / <process.h>, which would put the POSIX (or CRT) names into
// every translation unit that includes <meta>. The declarations match the C
// libraries' own (pid_t is int on these platforms).
#if defined(_WIN32)
extern "C" int __cdecl _getpid(void);
#elif defined(__GLIBC__)
extern "C" int getpid(void) noexcept;
#else
extern "C" int getpid(void);
#endif

namespace std {
namespace meta {

// ---- program side: the answer to a query --------------------------------

/// A handle of the running native call for __v (8 bytes: generation in the
/// high half, index in the low half).
template <class _Tp> consteval wire_data __native_handle_of(const _Tp &__v) {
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
  if constexpr (is_same_v<_Tp, info>)
    return wire_data::list({wire_data(::std::string_view("h")),
                            __native_handle_of(__v)});
  else if constexpr (is_same_v<_Tp, access_context>)
    return wire_data::list({wire_data(::std::string_view("a")),
                            __native_handle_of(__v.scope()),
                            __native_handle_of(__v.designating_class())});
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
      __l.push_back(__native_handle_of(__r));
    return wire_data::list({wire_data(::std::string_view("l")),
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
  ::std::string __s;
  wire_data::list({wire_data(0), __native_encode(__v)}).__serialize(__s);
  __builtin_ti_native(7, __s.data(), __s.size());
  return true;
}
/// The same for extract<T>: the value as wire<T> writes it.
template <class _Tp> consteval bool __native_answer_wire(const _Tp &__v) {
  ::std::string __s;
  wire_data::list({wire_data(0), wire<_Tp>::to(__v)}).__serialize(__s);
  __builtin_ti_native(7, __s.data(), __s.size());
  return true;
}
/// The same for a query whose std::meta function returns nothing.
consteval bool __native_answer_void() {
  ::std::string __s;
  wire_data::list({wire_data(0), wire_data::list({wire_data(
                                     ::std::string_view("v"))})})
      .__serialize(__s);
  __builtin_ti_native(7, __s.data(), __s.size());
  return true;
}

/// An empty range of reflections, as an argument of a query.
struct __native_no_infos {
  constexpr const info *begin() const noexcept { return nullptr; }
  constexpr const info *end() const noexcept { return nullptr; }
};

/// A reflection crosses as a handle of the native call (4.4): the program
/// passes ^^T, native code gets a std::meta::native::info.
template <> struct wire<info> {
  static consteval wire_data to(info __r) {
    const char *__p = __builtin_ti_native(9, __r);
    return wire_data(__wire_get8(__p, __p + 8));
  }
  static consteval info from(const wire_data &__d) {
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
template <> struct wire<native::info> {
  static constexpr wire_data to(native::info __r) {
    return wire_data(__r.__handle());
  }
  static constexpr native::info from(const wire_data &__d) {
    return native::info(__d.template as<unsigned long long>(), 0);
  }
};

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

class access_context {
  info __scope_, __designating_class_;

public:
  access_context() = delete;
  constexpr access_context(info __s, info __d, int) noexcept
      : __scope_(__s), __designating_class_(__d) {}
  info scope() const noexcept { return __scope_; }
  info designating_class() const noexcept { return __designating_class_; }
  /// The place of the native call.
  static access_context current();
  static access_context unprivileged();
  static access_context unchecked() noexcept {
    return access_context(info(), info(), 0);
  }
  access_context via(info __cls) const;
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
inline bool __find_host(__host_fn &__f, __host_free_fn &__free) {
  using __get_fn = void (*)(__host_fn *, __host_free_fn *);
  const char *__e = ::std::getenv("GCPP_NATIVE_HOST");
  if (!__e)
    return false;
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
inline wire_data __ask(const wire_data &__query) {
  static __host_fn __host = nullptr;
  static __host_free_fn __host_free = nullptr;
  if (!__host && !__find_host(__host, __host_free))
    throw exception("std::meta::native: not called from the compiler (no "
                    "native call is running)");
  ::std::string __qin;
  __query.__serialize(__qin);
  char *__qout = nullptr;
  unsigned long long __n = 0;
  int __status = __host(__qin.data(), __qin.size(), &__qout, &__n);
  ::std::string __res(__qout ? __qout : "", __qout ? __n : 0);
  if (__qout)
    __host_free(__qout);
  if (__status != 0)
    throw exception(__res);
  const char *__p = __res.data();
  wire_data __a = wire_data::__parse(__p, __p + __res.size());
  if (__a[0].as<long long>() != 0)
    throw exception(__a[1].as<::std::string>());
  return __a[1];
}

// Arguments, encoded by their type.
inline wire_data __arg(info __r) {
  return wire_data::list(
      {wire_data(::std::string_view("h")), wire_data(__r.__handle())});
}
inline wire_data __arg(const access_context &__c) {
  return wire_data::list({wire_data(::std::string_view("a")),
                          wire_data(__c.scope().__handle()),
                          wire_data(__c.designating_class().__handle())});
}
inline wire_data __arg(bool __b) {
  return wire_data::list({wire_data(::std::string_view("u")),
                          wire_data(static_cast<unsigned long long>(__b))});
}
inline wire_data __arg(::std::string_view __s) {
  return wire_data::list(
      {wire_data(::std::string_view("s")), wire_data(__s)});
}
inline wire_data __arg(const char *__s) {
  return __arg(::std::string_view(__s));
}
inline wire_data __arg(const ::std::string &__s) {
  return __arg(::std::string_view(__s));
}
template <class _Tp>
  requires(is_integral_v<_Tp> && !is_same_v<_Tp, bool>) || is_enum_v<_Tp>
wire_data __arg(_Tp __v) {
  if constexpr (is_unsigned_v<_Tp>)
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
  ::std::vector<wire_data> __l;
  for (info __i : __r)
    __l.push_back(wire_data(__i.__handle()));
  return wire_data::list(
      {wire_data(::std::string_view("l")), wire_data::list(__l)});
}

/// The answer's value as the result kind of the table.
inline info __result_info(const wire_data &__v) {
  return info(__v[1].as<unsigned long long>(), 0);
}
inline bool __result_bool(const wire_data &__v) {
  return __v[1].as<unsigned long long>() != 0;
}
inline ::std::size_t __result_size(const wire_data &__v) {
  return __v[1].as<::std::size_t>();
}
inline ::std::string __result_text(const wire_data &__v) {
  return __v[1].as<::std::string>();
}
inline ::std::vector<info> __result_infos(const wire_data &__v) {
  wire_data __l = __v[1];
  ::std::vector<info> __r;
  for (::std::size_t __i = 0, __n = __l.size(); __i != __n; ++__i)
    __r.push_back(info(__l[__i].as<unsigned long long>(), 0));
  return __r;
}
inline access_context __result_access(const wire_data &__v) {
  return access_context(info(__v[1].as<unsigned long long>(), 0),
                        info(__v[2].as<unsigned long long>(), 0), 0);
}
inline member_offset __result_offset(const wire_data &__v) {
  return member_offset{__v[1].as<__PTRDIFF_TYPE__>(),
                       __v[2].as<__PTRDIFF_TYPE__>()};
}
inline source_location __result_location(const wire_data &__v) {
  source_location __l;
  __l.__file = __v[1].as<::std::string>();
  __l.__line = __v[2].as<unsigned>();
  __l.__column = __v[3].as<unsigned>();
  __l.__function = __v[4].as<::std::string>();
  return __l;
}
inline operators __result_operator(const wire_data &__v) {
  return static_cast<operators>(__v[1].as<long long>());
}
inline strong_ordering __result_ordering(const wire_data &__v) {
  long long __o = __v[1].as<long long>();
  return __o < 0 ? strong_ordering::less
                 : __o > 0 ? strong_ordering::greater
                           : strong_ordering::equal;
}

template <class... _Args>
wire_data __query(::std::string_view __name, const _Args &...__a) {
  return __ask(wire_data::list({wire_data(__name), __arg(__a)...}));
}

/// The value of the constant, variable or enumerator \p __r reflects, as a
/// _Tp (a type that crosses: wire<_Tp> has to and from).
template <class _Tp> _Tp extract(info __r) {
  static constexpr const char *__name =
      __builtin_ti_native_ref(3, (_Tp *)nullptr);
  return wire<_Tp>::from(__query("extract", __name, __r));
}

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

#define __TIN_NATIVE_QUERY(__name, __kind)                                     \
  template <class... _Args>                                                    \
  __TIN_KIND_##__kind __name(const _Args &...__a) {                            \
    __TIN_RESULT_##__kind(__query(#__name, __a...));                           \
  }
#include <__meta/native_queries.def>
#undef __TIN_NATIVE_QUERY

inline access_context access_context::current() {
  return __result_access(__query("access_context::current"));
}
inline access_context access_context::unprivileged() {
  return __result_access(__query("access_context::unprivileged"));
}
inline access_context access_context::via(info __cls) const {
  return __result_access(__query(".via", *this, __cls));
}

} // namespace native
} // namespace meta
} // namespace std

template <> struct std::hash<std::meta::native::info> {
  ::std::size_t operator()(std::meta::native::info __r) const noexcept {
    return ::std::hash<unsigned long long>()(__r.__handle());
  }
};

#endif

#endif // __CLANG_META_NATIVE_QUERY_H
