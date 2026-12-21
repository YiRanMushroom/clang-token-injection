/*===---- __meta/native_query.h - <meta>: std::meta::native ----------------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * Asking the compiler from native code.
 *
 * Native side: namespace std::meta::native. A query is a wire_data list
 *   { name, argument... }
 * sent to the compiler through the host table of the process this code runs
 * in (__gcpp_native_host, which every clang executable and the libraries that
 * embed the compiler export, and the compiler and clang-native-helper fill
 * in; clang/Sema/NativeHost.h, which gives the order it is looked for in).
 * An argument is a list
 * whose first element is its kind:
 *   { "h", handle }            a reflection (native::info)
 *   { "a", handle, handle }    an access_context (scope, designating class)
 *   { "s", text }              text
 *   { "i", n } / { "u", n }    an integer / a bool or unsigned integer
 *   { "l", { handle... } }     a range of reflections
 * The compiler answers directly, with the compiler code of the std::meta
 * function of that name, at the place of the native call (nothing is
 * evaluated, SemaNativeQuery.cpp): { 0, value } (the value encoded by its
 * type) or { 1, message } (the query failed: native::exception). The name
 * may be qualified within std::meta ("access_context::current").
 *
 * The functions of std::meta::native are generated from one table,
 * native_queries.def: a name and the kind of its result. Arguments are
 * encoded by their own types.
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
#include <utility>
#include <cstdlib>

// The lookup of a symbol among the loaded modules, for __find_host:
// declared here rather than by including <windows.h> / <psapi.h> /
// <dlfcn.h> / <link.h> / <mach-o/dyld.h>, which would put their names into
// every translation unit that includes <meta>. The declarations match the
// system's own (HMODULE, FARPROC, HANDLE, DWORD; dlsym, dlopen, dlclose,
// dl_iterate_phdr; the dyld image list).
#if defined(_WIN32)
struct HINSTANCE__;
extern "C" __declspec(dllimport) HINSTANCE__ *__stdcall
GetModuleHandleW(const wchar_t *);
using __gcpp_farproc = __INTPTR_TYPE__(__stdcall *)();
extern "C" __declspec(dllimport) __gcpp_farproc __stdcall
GetProcAddress(HINSTANCE__ *, const char *);
extern "C" __declspec(dllimport) void *__stdcall GetCurrentProcess();
extern "C" int __stdcall K32EnumProcessModules(void *, HINSTANCE__ **,
                                               unsigned long, unsigned long *);
#elif defined(__GLIBC__)
extern "C" void *dlsym(void *__restrict, const char *__restrict) noexcept;
extern "C" void *dlopen(const char *, int) noexcept;
extern "C" int dlclose(void *) noexcept;
#else
extern "C" void *dlsym(void *__restrict, const char *__restrict);
extern "C" void *dlopen(const char *, int);
extern "C" int dlclose(void *);
#endif
#if defined(__linux__)
struct dl_phdr_info;
extern "C" int dl_iterate_phdr(int (*)(dl_phdr_info *, __SIZE_TYPE__, void *),
                               void *);
#elif defined(__APPLE__)
extern "C" unsigned int _dyld_image_count();
extern "C" const char *_dyld_get_image_name(unsigned int);
#endif

namespace std {
namespace meta {

enum class class_key; // token-reflections.h

/// A reflection crosses as a handle of the native call: the program
/// passes ^^T, native code gets a std::meta::native::info.
template <class _Tp>
  requires same_as<_Tp, info>
struct wire<_Tp> {
  static consteval __lazy_t<_Tp, wire_data> to(info __r) {
    const char *__p = __builtin_ti_native(9, __r);
    return __lazy_t<_Tp, wire_data>(__wire_read64(__p, __p + 8));
  }
  static consteval info from(const __lazy_t<_Tp, wire_data> &__d) {
    return __builtin_ti_native_type(1, __d.template as<unsigned long long>());
  }
};
// The native code has native::info where the program has info: a
// reflection crosses both ways (wire<info> has to and from), so this is not
// translate_wire (which is for types without from), but the same spelling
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
    return native::__handles::__info(__d.template as<unsigned long long>());
  }
};

// ---- program side: token sequences in native code -----------------
// A native::token_sequence is a handle of the reflection that the program's
// token_sequence holds (wire<token_sequence>).

consteval token_sequence __native_tokens_of(info __r) {
  return __r == info() ? token_sequence() : token_sequence(__token_tag(), __r);
}

// ---- program side: a token's spelling ----------------------------------

/// The characters of the token __t: for a token from source, as written (a
/// literal with its prefix and quotes); for a token of tokenize, its
/// characters in the string; for an entity or value token, a spelling for
/// people only, as display_string_of.
consteval ::std::string_view spelling_of(token __t) {
  __token_text __s(__builtin_ti_token_text(5, __t.__info()));
  return ::std::string_view(__s.data(), __s.size());
}

// ---- program side: lookup, dependencies, diagnostics in files ----------

/// What the name \p __name means at \p __scope, looked up as if written
/// there (a qualified name as written; a type-id or an id-expression is
/// parsed there): the null reflection if nothing is found; throws if the
/// result is not one entity.
consteval info lookup(info __scope, string_view __name) {
  if (const char *__e =
          __builtin_ti_native(10, __scope, __name.data(), __name.size()))
    __library_error(__e);
  return __builtin_ti_native_type(3, __scope, __name.data(), __name.size());
}
/// The same for tokens: a name, a type-id or an id-expression
/// (std::vector<int>).
consteval info lookup(info __scope, const token_sequence &__tokens) {
  if (const char *__e = __builtin_ti_native(14, __scope, __tokens.__info()))
    __library_error(__e);
  return __builtin_ti_native_type(4, __scope, __tokens.__info());
}
/// This compilation read the file \p __path: it goes to the dependency
/// output (-MD). A relative path is relative to the directory of the source
/// file of the call. Returns the path recorded, made absolute.
consteval string_view depends_on(string_view __path) {
  return __builtin_ti_native(11, __path.data(), __path.size());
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
  (void)__builtin_ti_native(13, __r, 0, __msg.data(), __msg.size());
}
/// A note at the declaration \p __r reflects (at the call if it has no
/// place), attached to the diagnostic reported before it.
consteval void note_at(info __r, string_view __msg) {
  (void)__builtin_ti_native(13, __r, 2, __msg.data(), __msg.size());
}

// ---- native side --------------------------------------------------------

namespace native {

// The native side is instantiated only by native code: its functions are
// templates whose bodies depend on a template parameter (see wire.h).

/// The access context of native code, as std::meta::access_context: a
/// scope and a designating class. current() and unprivileged() are
/// answered by the compiler.
class access_context {
  friend struct __handles;
  info __scope_, __designating_class_;

  constexpr access_context(info __s, info __d, int) noexcept
      : __scope_(__s), __designating_class_(__d) {}

public:
  access_context() = delete;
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

/// Where a declaration is, as source_location_of(r) answers in native code.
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

/// The host table of the process (clang/Sema/NativeHost.h): the compiler's
/// answer function and the function that frees its answers.
struct __host_table {
  __host_fn __query;
  __host_free_fn __free;
};
/// The process's host table, looked for in the order of
/// clang/Sema/NativeHost.h (the compiler's find() uses the same one); null
/// when no module exports one.
template <class = void> __host_table *__find_host() {
  constexpr const char *__name = "__gcpp_native_host";
  void *__sym = nullptr;
#if defined(_WIN32)
  __sym = reinterpret_cast<void *>(
      ::GetProcAddress(::GetModuleHandleW(nullptr), __name));
  if (!__sym) {
    // The loaded modules, the executable first.
    ::std::vector<HINSTANCE__ *> __m(64);
    unsigned long __need = 0;
    while (::K32EnumProcessModules(
               ::GetCurrentProcess(), __m.data(),
               static_cast<unsigned long>(__m.size() * sizeof(void *)),
               &__need) &&
           __need > __m.size() * sizeof(void *))
      __m.resize(__need / sizeof(void *));
    for (::std::size_t __i = 1, __n = __need / sizeof(void *);
         __i < __n && __i < __m.size() && !__sym; ++__i)
      __sym = reinterpret_cast<void *>(::GetProcAddress(__m[__i], __name));
  }
#else
  // RTLD_DEFAULT; then RTLD_LAZY | RTLD_NOLOAD.
#if defined(__APPLE__)
  __sym = ::dlsym(reinterpret_cast<void *>(-2), __name);
  constexpr int __noload = 0x1 | 0x10;
#else
  __sym = ::dlsym(nullptr, __name);
  constexpr int __noload = 0x1 | 0x4;
#endif
#if defined(__linux__)
  struct __found {
    const char *__name;
    void *__sym;
  } __f{__name, nullptr};
  if (!__sym)
    ::dl_iterate_phdr(
        [](dl_phdr_info *__info, __SIZE_TYPE__, void *__data) {
          // dl_phdr_info starts with dlpi_addr, then dlpi_name, on every
          // ELF system; the executable has no name (looked in above).
          const char *__file = *reinterpret_cast<const char *const *>(
              reinterpret_cast<const char *>(__info) + sizeof(void *));
          if (!*__file)
            return 0;
          void *__h = ::dlopen(__file, __noload);
          if (!__h)
            return 0;
          __found *__f = static_cast<__found *>(__data);
          __f->__sym = ::dlsym(__h, __f->__name);
          ::dlclose(__h);
          return __f->__sym ? 1 : 0;
        },
        &__f);
  if (!__sym)
    __sym = __f.__sym;
#elif defined(__APPLE__)
  for (unsigned int __i = 1, __n = ::_dyld_image_count(); __i < __n && !__sym;
       ++__i)
    if (void *__h = ::dlopen(::_dyld_get_image_name(__i), __noload)) {
      __sym = ::dlsym(__h, __name);
      ::dlclose(__h);
    }
#else
  (void)__noload;
#endif
#endif
  using __get_fn = __host_table *(*)();
  return __sym ? reinterpret_cast<__get_fn>(__sym)() : nullptr;
}

/// Sends a query; returns the answer's value (its first element is the
/// kind), or throws native::exception.
template <class _Dp = void>
wire_data __ask(const __lazy_t<_Dp, wire_data> &__query) {
  using wire_data = __lazy_t<_Dp, ::std::meta::wire_data>;
  // Looked up once: the executable does not change.
  static __host_table *const __table = __find_host();
  if (!__table)
    throw exception("not running inside the compiler: no module of the "
                    "program exports '__gcpp_native_host'");
  __host_fn __host = __table->__query;
  __host_free_fn __host_free = __table->__free;
  if (!__host || !__host_free)
    throw exception("no native call is running");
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
/// A value that is already encoded (reflect_constant's { "v", value }).
template <class _Wp>
  requires same_as<_Wp, ::std::meta::wire_data>
wire_data __arg(const _Wp &__w) {
  return __w;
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
  return __arg(::std::string_view(__s));
}
template <class _Dp = void> wire_data __arg(const ::std::string &__s) {
  return __arg(::std::string_view(__s));
}
template <class _Tp>
  requires(__is_integral(_Tp) && !is_same_v<_Tp, bool>) || is_enum_v<_Tp>
wire_data __arg(_Tp __v) {
  using wire_data = __lazy_t<_Tp, ::std::meta::wire_data>;
  // A character piece of tokenize, id or str_lit: text, not a number.
  if constexpr (is_same_v<_Tp, char>) {
    return __arg(::std::string_view(&__v, 1));
  } else {
    // At its own width: wire_data takes an integer of any width.
    using _Ip = typename ::std::conditional_t<
        is_enum_v<_Tp>, ::std::underlying_type<_Tp>,
        ::std::type_identity<_Tp>>::type;
    return wire_data::list(
        {wire_data(::std::string_view(__is_signed(_Ip) ? "i" : "u")),
         wire_data(static_cast<_Ip>(__v))});
  }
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
  return __handles::__info(__v[1].template as<unsigned long long>());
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
    __r.push_back(
        __handles::__info(__l[__i].template as<unsigned long long>()));
  return __r;
}
template <class _W> access_context __result_access(const _W &__v) {
  return __handles::__access(__v[1].template as<unsigned long long>(),
                             __v[2].template as<unsigned long long>());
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

// __query whose wire_data type depends on _Dp, so that a caller that is not
// otherwise a template (a member with _Dp = void) instantiates nothing until
// it is called.
template <class _Dp, class... _Args>
__lazy_t<_Dp, wire_data> __lazy_query(::std::string_view __name,
                                      const _Args &...__a) {
  return __query(__name, __a...);
}

// ---- values of structural types ------------------------------------
// extract, reflect_constant and reflect_constant_array read and build a value
// by what the language says about its type, as the compiler does
// (SemaNativeQuery.cpp, LibraryValues): scalars, enumerations, info, token
// sequences, arrays, classes whose bases and non-static data members are all
// public and none mutable (the list of the bases, then the members, in
// order), and a type with a structural_interface, encoded as its
// representation r (to_structural and from_structural run here, in native
// code).

class token_sequence;

/// The type of the representation r of a _Tp (what its
/// structural_interface's to_structural returns).
template <class _Tp>
using __structural_r = remove_cvref_t<decltype(
    ::std::meta::structural_interface<_Tp>::to_structural(
        declval<const _Tp &>()))>;
/// Whether _Tp has a structural_interface with both directions.
template <class _Tp>
concept __has_interface =
    requires(const _Tp &__v, const __structural_r<_Tp> &__r) {
      ::std::meta::structural_interface<_Tp>::from_structural(__r);
    };

template <class _Tp> consteval bool __structural_check();

/// A class structural by the standard rule (its own interface unused): the
/// compiler's conditions on the class itself (the same as the program
/// side's, Sema::isStructuralClassShape), then its bases and members cross.
/// A union does not: which member is active is not known.
template <class _Tp> consteval bool __structural_by_rule() {
  if constexpr (!is_class_v<_Tp> || is_union_v<_Tp> ||
                !__builtin_ti_native_ref(6, (_Tp *)nullptr)) {
    return false;
  } else {
    constexpr auto __ctx = ::std::meta::access_context::unchecked();
    bool __ok = true;
    template for (constexpr ::std::meta::info __b : ::std::define_static_array(
                      ::std::meta::bases_of(^^_Tp, __ctx)))
      __ok = __ok &&
             __structural_check<typename[:::std::meta::type_of(__b):]>();
    template for (constexpr ::std::meta::info __d : ::std::define_static_array(
                      ::std::meta::nonstatic_data_members_of(^^_Tp, __ctx)))
      __ok = __ok &&
             __structural_check<typename[:::std::meta::type_of(__d):]>();
    return __ok;
  }
}

/// Whether a _Tp crosses as a structural value (extract, reflect_constant).
template <class _Tp> consteval bool __structural_check() {
  using _Up = remove_cv_t<_Tp>;
  if constexpr (__is_arithmetic(_Up) || is_enum_v<_Up> ||
                is_same_v<_Up, info> || is_same_v<_Up, token_sequence>)
    return true;
  else if constexpr (is_array_v<_Up>)
    return extent_v<_Up> != 0 && __structural_check<remove_extent_t<_Up>>();
  else if constexpr (__structural_by_rule<_Up>())
    return true;
  else if constexpr (__has_interface<_Up>)
    return __structural_check<__structural_r<_Up>>();
  else
    return false;
}
template <class _Tp>
concept __structural = __structural_check<_Tp>();

/// The encoding of the structural value __v, as the compiler reads it.
template <__structural _Tp> wire_data __structural_to(const _Tp &__v) {
  using wire_data = __lazy_t<_Tp, ::std::meta::wire_data>;
  if constexpr (__is_arithmetic(_Tp)) {
    return wire_data(__v);
  } else if constexpr (is_enum_v<_Tp>) {
    return wire_data(static_cast<underlying_type_t<_Tp>>(__v));
  } else if constexpr (is_same_v<_Tp, info>) {
    return wire_data(__v.__handle());
  } else if constexpr (is_same_v<_Tp, token_sequence>) {
    return wire_data(__v.__info().__handle());
  } else if constexpr (is_array_v<_Tp>) {
    if constexpr (__wire_packable<remove_extent_t<_Tp>> &&
                  !__is_floating_point(remove_extent_t<_Tp>)) {
      return wire_data::__packed(__v + 0, extent_v<_Tp>);
    } else {
      ::std::vector<wire_data> __l;
      for (const auto &__x : __v)
        __l.push_back(__structural_to(__x));
      return wire_data::list(__l);
    }
  } else if constexpr (__structural_by_rule<_Tp>()) {
    constexpr auto __ctx = ::std::meta::access_context::unchecked();
    ::std::vector<wire_data> __l;
    template for (constexpr ::std::meta::info __b : ::std::define_static_array(
                      ::std::meta::bases_of(^^_Tp, __ctx)))
      __l.push_back(__structural_to(
          static_cast<const typename[:::std::meta::type_of(__b):] &>(__v)));
    template for (constexpr ::std::meta::info __d : ::std::define_static_array(
                      ::std::meta::nonstatic_data_members_of(^^_Tp, __ctx)))
      __l.push_back(__structural_to(__v.[:__d:]));
    return wire_data::list(__l);
  } else {
    return __structural_to(
        ::std::meta::structural_interface<_Tp>::to_structural(__v));
  }
}

template <__structural _Tp>
_Tp __structural_from(const __lazy_t<_Tp, wire_data> &__d);

/// Sets __x, a _Tp that exists, to the value encoded in __d.
template <__structural _Tp>
void __structural_assign(_Tp &__x, const __lazy_t<_Tp, wire_data> &__d) {
  if constexpr (__is_arithmetic(_Tp)) {
    __x = __d.template as<_Tp>();
  } else if constexpr (is_enum_v<_Tp>) {
    __x = static_cast<_Tp>(__d.template as<underlying_type_t<_Tp>>());
  } else if constexpr (is_same_v<_Tp, info>) {
    __x = __handles::__info(__d.template as<unsigned long long>());
  } else if constexpr (is_same_v<_Tp, token_sequence>) {
    __x = __handles::__sequence(__d.template as<unsigned long long>());
  } else if constexpr (is_array_v<_Tp>) {
    __wire_check_size<_Tp>(__d, extent_v<_Tp>);
    for (::std::size_t __i = 0; __i != extent_v<_Tp>; ++__i)
      __structural_assign(__x[__i], __d[__i]);
  } else if constexpr (__structural_by_rule<_Tp>()) {
    constexpr auto __ctx = ::std::meta::access_context::unchecked();
    constexpr ::std::size_t __n =
        ::std::meta::bases_of(^^_Tp, __ctx).size() +
        ::std::meta::nonstatic_data_members_of(^^_Tp, __ctx).size();
    __wire_check_size<_Tp>(__d, __n);
    ::std::size_t __i = 0;
    template for (constexpr ::std::meta::info __b : ::std::define_static_array(
                      ::std::meta::bases_of(^^_Tp, __ctx)))
      __structural_assign(
          static_cast<typename[:::std::meta::type_of(__b):] &>(__x),
          __d[__i++]);
    template for (constexpr ::std::meta::info __m : ::std::define_static_array(
                      ::std::meta::nonstatic_data_members_of(^^_Tp, __ctx)))
      __structural_assign(__x.[:__m:], __d[__i++]);
  } else {
    __x = __structural_from<_Tp>(__d);
  }
}
/// Whether the class \p _Tp, structural by the standard rule, is built by
/// aggregate initialization from its bases and members in order, so that
/// none of them needs a default constructor (a member structural by its
/// interface often has none). Not for array members: a function cannot
/// return one.
template <class _Tp> consteval bool __structural_by_aggregate() {
  if constexpr (!is_class_v<_Tp> || !is_aggregate_v<_Tp>) {
    return false;
  } else {
    for (::std::meta::info __m : ::std::meta::nonstatic_data_members_of(
             ^^_Tp, ::std::meta::access_context::unchecked()))
      if (::std::meta::is_array_type(::std::meta::type_of(__m)))
        return false;
    return true;
  }
}
/// The types of \p _Tp's bases, then of its members: the elements of its
/// aggregate initialization.
template <class _Tp>
consteval ::std::vector<::std::meta::info> __structural_parts() {
  constexpr auto __ctx = ::std::meta::access_context::unchecked();
  ::std::vector<::std::meta::info> __p;
  for (::std::meta::info __b : ::std::meta::bases_of(^^_Tp, __ctx))
    __p.push_back(::std::meta::type_of(__b));
  for (::std::meta::info __m :
       ::std::meta::nonstatic_data_members_of(^^_Tp, __ctx))
    __p.push_back(::std::meta::remove_cv(::std::meta::type_of(__m)));
  return __p;
}
/// A _Tp built by aggregate initialization from the parts encoded in __d.
template <class _Tp, ::std::size_t... _Ip>
_Tp __structural_aggregate(const __lazy_t<_Tp, wire_data> &__d,
                           ::std::index_sequence<_Ip...>) {
  static constexpr auto __parts =
      ::std::define_static_array(__structural_parts<_Tp>());
  return _Tp{__structural_from<typename[:__parts[_Ip]:]>(__d[_Ip])...};
}

/// A value built from its encoding: by its interface, from_structural(r); an
/// aggregate from its parts; else value-initialized, then each member
/// assigned.
template <__structural _Tp>
_Tp __structural_from(const __lazy_t<_Tp, wire_data> &__d) {
  if constexpr (is_class_v<_Tp> && !__structural_by_rule<_Tp>()) {
    return ::std::meta::structural_interface<_Tp>::from_structural(
        __structural_from<__structural_r<_Tp>>(__d));
  } else if constexpr (__structural_by_aggregate<_Tp>()) {
    constexpr ::std::size_t __n = __structural_parts<_Tp>().size();
    __wire_check_size<_Tp>(__d, __n);
    return __structural_aggregate<_Tp>(__d,
                                       ::std::make_index_sequence<__n>());
  } else {
    _Tp __x{};
    __structural_assign(__x, __d);
    return __x;
  }
}

/// The value of the constant, variable or enumerator \p __r reflects, as a
/// _Tp.
template <class _Tp> _Tp extract(info __r) {
  static constexpr const char *__name =
      __builtin_ti_native_ref(3, (_Tp *)nullptr);
  if constexpr (__structural<_Tp>) {
    return __structural_from<_Tp>(
        __lazy_query<_Tp>("extract", __name, __r));
  } else {
    static_assert(__structural<_Tp>, "the type is not a structural type");
    __builtin_unreachable();
  }
}

// ---- token sequences in native code -------------------------------

class token;
class token_sequence;
template <class _Dp = void> wire_data __arg(const token &__t);
template <class _Dp = void> wire_data __arg(const token_sequence &__s);

/// A token in native code, valid only during the native call that
/// obtained it: a handle of the program's token.
class token {
  friend struct __handles;
  info __r_;

  constexpr explicit token(info __r, int) noexcept : __r_(__r) {}

public:
  /// The null token, as std::meta::token{}: the end of an empty sequence.
  constexpr token() noexcept = default;
  constexpr info __info() const noexcept { return __r_; }
};

/// A token sequence in native code, valid only during the native call
/// that obtained it; token_sequence{} is the empty sequence. The operations
/// are those of std::meta::token_sequence, answered by the compiler.
class token_sequence {
  friend struct __handles;
  info __r_;

  constexpr explicit token_sequence(info __r, int) noexcept : __r_(__r) {}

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
    iterator &operator++() noexcept {
      ++__i_;
      return *this;
    }
    iterator operator++(int) noexcept {
      iterator __t = *this;
      ++__i_;
      return __t;
    }
    iterator &operator--() noexcept {
      --__i_;
      return *this;
    }
    iterator operator--(int) noexcept {
      iterator __t = *this;
      --__i_;
      return __t;
    }
    iterator &operator+=(difference_type __n) noexcept {
      __i_ += __n;
      return *this;
    }
    iterator &operator-=(difference_type __n) noexcept {
      __i_ -= __n;
      return *this;
    }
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
  template <class _Dp = void>
  token_sequence subseq(size_type __pos, size_type __n = npos) const;

  template <class _Dp = void>
  token_sequence operator+(const token_sequence &__o) const;
  template <class _Dp = void> token_sequence operator+(const token &__t) const;
  template <class _Dp = void>
  token_sequence &operator+=(const token_sequence &__o) {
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
constexpr info __handles::__info(unsigned long long __h) noexcept {
  return info(__h, 0);
}
constexpr token __handles::__token(unsigned long long __h) noexcept {
  return token(__info(__h), 0);
}
constexpr token_sequence
__handles::__sequence(unsigned long long __h) noexcept {
  return token_sequence(__info(__h), 0);
}
constexpr access_context
__handles::__access(unsigned long long __scope,
                    unsigned long long __cls) noexcept {
  return access_context(__info(__scope), __info(__cls), 0);
}

template <class _W> token __result_token(const _W &__v) {
  return __handles::__token(__v[1].template as<unsigned long long>());
}
template <class _W> token_sequence __result_tokens(const _W &__v) {
  return __handles::__sequence(__v[1].template as<unsigned long long>());
}

template <class _Dp = void>
bool operator==(const token &__a, const token &__b) {
  // Equal handles are equal tokens; other tokens may still be equal.
  return __a.__info() == __b.__info() ||
         __result_bool(__lazy_query<_Dp>("__native_token_eq", __a, __b));
}
template <class _Dp>
token_sequence::token_sequence(const token &__t)
    : token_sequence(token_sequence().template operator+<_Dp>(__t)) {}
template <class _Dp>
token_sequence::size_type token_sequence::size() const {
  if (__r_ == info())
    return 0;
  return __result_size(__lazy_query<_Dp>("__native_tokens_size", *this));
}
template <class _Dp>
token token_sequence::operator[](size_type __i) const {
  return __result_token(__lazy_query<_Dp>("__native_tokens_at", *this, __i));
}
template <class _Dp>
token token_sequence::front() const {
  return __result_token(__lazy_query<_Dp>("__native_tokens_front", *this));
}
template <class _Dp>
token token_sequence::back() const {
  return __result_token(__lazy_query<_Dp>("__native_tokens_back", *this));
}
template <class _Dp>
token_sequence token_sequence::subseq(size_type __pos, size_type __n) const {
  return __result_tokens(
      __lazy_query<_Dp>("__native_tokens_subseq", *this, __pos, __n));
}
template <class _Dp>
token_sequence token_sequence::operator+(const token_sequence &__o) const {
  return __result_tokens(
      __lazy_query<_Dp>("__native_tokens_plus", *this, __o));
}
template <class _Dp>
token_sequence token_sequence::operator+(const token &__t) const {
  return __result_tokens(
      __lazy_query<_Dp>("__native_tokens_plus_token", *this, __t));
}
template <class _Dp = void>
token_sequence operator+(const token &__t, const token_sequence &__s) {
  return __result_tokens(
      __lazy_query<_Dp>("__native_token_plus_tokens", __t, __s));
}
template <class _Dp>
bool token_sequence::operator==(const token_sequence &__o) const {
  return __r_ == __o.__r_ ||
         __result_bool(__lazy_query<_Dp>("__native_tokens_eq", *this, __o));
}
template <class _Dp>
bool token_sequence::operator==(const token &__t) const {
  return __result_bool(
      __lazy_query<_Dp>("__native_tokens_eq_token", *this, __t));
}

using ::std::meta::punctuator;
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
/// Where the text of tokenize comes from, as in std::meta: the
/// text starts at file:line:column (1-based). A type of its own, so that
/// tokenize(text_origin{...}, ...) in native code finds only this tokenize.
struct text_origin {
  ::std::string_view file;
  unsigned line = 1;
  unsigned column = 1;
};
/// tokenize, with the text at \p __origin.
template <class... _Ts>
token_sequence tokenize(text_origin __origin, const _Ts &...__pieces) {
  return __result_tokens(__query("__tokenize_at", __origin.file,
                                 __origin.line, __origin.column,
                                 __pieces...));
}
template <class _Dp = void>
::std::string source_text_of(const token_sequence &__s) {
  return __result_text(__lazy_query<_Dp>("source_text_of", __s));
}
template <class _Dp = void>
::std::string pretty_string_of(const token_sequence &__s) {
  return __result_text(__lazy_query<_Dp>("pretty_string_of", __s));
}
template <class _Dp = void>
token_kind token_kind_of(const token &__t) {
  return static_cast<token_kind>(
      __lazy_query<_Dp>("token_kind_of", __t)[1].template as<long long>());
}
template <class _Dp = void>
punctuator punctuator_of(const token &__t) {
  return static_cast<punctuator>(
      __lazy_query<_Dp>("punctuator_of", __t)[1].template as<long long>());
}
template <class _Dp = void>
  requires(__native_preferred<_Dp>)
::std::string symbol_of(operators __o) {
  return __result_text(
      __lazy_query<_Dp>("__native_symbol_of_operator", __o));
}
template <class _Dp = void>
  requires(__native_preferred<_Dp>)
::std::string u8symbol_of(operators __o) {
  return __result_text(
      __lazy_query<_Dp>("__native_u8symbol_of_operator", __o));
}
template <class _Dp = void>
  requires(__native_preferred<_Dp>)
::std::string symbol_of(punctuator __p) {
  return __result_text(
      __lazy_query<_Dp>("__native_symbol_of_punctuator", __p));
}
template <class _Dp = void>
bool is_entity_token(const token &__t) {
  return __result_bool(__lazy_query<_Dp>("is_entity_token", __t));
}
template <class _Dp = void>
bool is_value_token(const token &__t) {
  return __result_bool(__lazy_query<_Dp>("is_value_token", __t));
}
/// Whether __t and the token after it were written with no space between
/// them.
template <class _Dp = void>
bool is_joint(const token &__t) {
  return __result_bool(__lazy_query<_Dp>("is_joint", __t));
}
/// The characters of the token __t (as std::meta::spelling_of).
template <class _Dp = void> ::std::string spelling_of(const token &__t) {
  return __result_text(__lazy_query<_Dp>("spelling_of", __t));
}
/// The value of the literal token __t (as std::meta::literal_of), as the
/// compiler reads it.
template <class _Dp = void> info literal_of(const token &__t) {
  return __result_info(__lazy_query<_Dp>("literal_of", __t));
}
/// gtl::literal_value<_Tp>(__t) in native code: the value of the literal
/// token __t as the compiler reads it, converted to _Tp (arithmetic) there
/// by the rules of the compile-time literal_value.
template <class _Tp> _Tp __literal_value(const token &__t) {
  static constexpr const char *__name =
      __builtin_ti_native_ref(3, (_Tp *)nullptr);
  return __structural_from<_Tp>(
      __lazy_query<_Tp>("literal_value", __name, __t));
}
/// The text of the ordinary or UTF-8 string literal token __t.
template <class _Dp = void> ::std::string __literal_text(const token &__t) {
  return __result_text(__lazy_query<_Dp>("__literal_text", __t));
}
/// The entity an entity token holds.
template <class _Dp = void>
info entity_of(const token &__t) {
  return __result_info(__lazy_query<_Dp>("entity_of", __t));
}
/// A warning, or a note attached to the diagnostic reported before it, at
/// the token or token sequence __t (as std::meta::warning_at and note_at).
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
/// A note at the first token of __s whose text is pretty_string_of(__s), as
/// std::meta::note_at(__s): shows a sequence a macro made.
template <class _Dp = void> void note_at(const token_sequence &__s) {
  note_at(__s, pretty_string_of<_Dp>(__s));
}

// The result type and the decoding of the answer for each result kind of
// native_queries.def.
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

// One function of std::meta::native per row of the table: the query of
// that name, its arguments encoded by their types.
#define __TIN_NATIVE_QUERY(__name, __kind)                                     \
  template <class... _Args>                                                    \
  __TIN_KIND_##__kind __name(const _Args &...__a) {                            \
    __TIN_RESULT_##__kind(__query(#__name, __a...));                           \
  }
#include <__meta/native_queries.def>
#undef __TIN_NATIVE_QUERY
#undef __TIN_KIND_info
#undef __TIN_KIND_bool
#undef __TIN_KIND_size
#undef __TIN_KIND_text
#undef __TIN_KIND_infos
#undef __TIN_KIND_access
#undef __TIN_KIND_offset
#undef __TIN_KIND_location
#undef __TIN_KIND_operator
#undef __TIN_KIND_ordering
#undef __TIN_KIND_void
#undef __TIN_KIND_tokens
#undef __TIN_RESULT_info
#undef __TIN_RESULT_bool
#undef __TIN_RESULT_size
#undef __TIN_RESULT_text
#undef __TIN_RESULT_infos
#undef __TIN_RESULT_access
#undef __TIN_RESULT_offset
#undef __TIN_RESULT_location
#undef __TIN_RESULT_operator
#undef __TIN_RESULT_ordering
#undef __TIN_RESULT_void
#undef __TIN_RESULT_tokens

// Results that the table's kinds do not cover.
template <class _Dp = void>
access_kind current_access() {
  return static_cast<access_kind>(
      __lazy_query<_Dp>("current_access")[1].template as<long long>());
}
template <class _Dp = void>
  requires(__native_preferred<_Dp>)
token_sequence access_specifier(access_kind __k) {
  return __result_tokens(
      __lazy_query<_Dp>("__native_access_specifier", __k));
}
#if defined(__cpp_impl_token_reflections)
template <class _Dp = void>
class_key class_key_of(info __d) {
  return static_cast<class_key>(
      __lazy_query<_Dp>("class_key_of", __d)[1].template as<long long>());
}
/// One entry per mem-initializer of the function-body \p __b: what it
/// initializes and its initializer.
template <class _Dp = void>
::std::vector<::std::pair<info, token_sequence>>
member_initializers_of(info __b) {
  auto __l = __lazy_query<_Dp>("member_initializers_of", __b)[1];
  __lazy_t<_Dp, ::std::vector<::std::pair<info, token_sequence>>> __r;
  for (::std::size_t __i = 0, __n = __l.size(); __i != __n; ++__i)
    __r.emplace_back(
        __handles::__info(__l[__i][0].template as<unsigned long long>()),
        __handles::__sequence(__l[__i][1].template as<unsigned long long>()));
  return __r;
}
#endif
/// One pair per macro of \p __d: its name and its replacement list.
template <class _Dp = void>
::std::vector<::std::pair<::std::string, ::std::string>>
preprocessor_definitions(info __d) {
  auto __l = __lazy_query<_Dp>("preprocessor_definitions", __d)[1];
  __lazy_t<_Dp, ::std::vector<::std::pair<::std::string, ::std::string>>>
      __r;
  for (::std::size_t __i = 0, __n = __l.size(); __i != __n; ++__i)
    __r.emplace_back(__l[__i][0].template as<::std::string>(),
                     __l[__i][1].template as<::std::string>());
  return __r;
}
/// A reflection of the value \p __v, of a type that crosses.
template <class _Tp> info reflect_constant(const _Tp &__v) {
  static constexpr const char *__name =
      __builtin_ti_native_ref(3, (_Tp *)nullptr);
  if constexpr (__structural<_Tp>) {
    using wire_data = __lazy_t<_Tp, ::std::meta::wire_data>;
    return __result_info(__lazy_query<_Tp>(
        "reflect_constant", __name,
        wire_data::list(
            {wire_data(::std::string_view("v")), __structural_to(__v)})));
  } else {
    static_assert(__structural<_Tp>, "the type is not a structural type");
    __builtin_unreachable();
  }
}
/// A reflection of an array holding the elements of \p __r.
template <class _Rg> info reflect_constant_array(const _Rg &__r) {
  using _Ep = ::std::remove_cvref_t<decltype(*::std::begin(__r))>;
  if constexpr (__structural<_Ep>) {
    static constexpr const char *__name =
        __builtin_ti_native_ref(3, (_Ep *)nullptr);
    using wire_data = __lazy_t<_Rg, ::std::meta::wire_data>;
    ::std::vector<wire_data> __l;
    for (const auto &__x : __r)
      __l.push_back(__structural_to(static_cast<const _Ep &>(__x)));
    return __result_info(__lazy_query<_Rg>(
        "reflect_constant_array", __name,
        wire_data::list({wire_data(::std::string_view("v")),
                         wire_data::list(__l)})));
  } else {
    static_assert(__structural<_Ep>,
                  "the element type is not a structural type");
    __builtin_unreachable();
  }
}

template <class _Dp>
access_context access_context::current() {
  return __result_access(__lazy_query<_Dp>("access_context::current"));
}
template <class _Dp>
access_context access_context::unprivileged() {
  return __result_access(__lazy_query<_Dp>("access_context::unprivileged"));
}
template <class _Dp>
access_context access_context::via(info __cls) const {
  return __result_access(__lazy_query<_Dp>(".via", *this, __cls));
}

// The functions <meta> defines through others (types.h, scope.h), defined
// the same way from the queries above: the compiler answers only those that
// are one std::meta builtin each.

/// ::std::<name>, as the program's standard library declares it (^^::std::x
/// in <meta>).
template <class _Dp> info __std_template(const char *__name) {
  __lazy_t<_Dp, ::std::string> __q = ::std::string("::std::") + __name;
  info __r = lookup(access_context::unprivileged<_Dp>().scope(), __q);
  if (__r == info())
    throw exception(::std::string("std::") + __name +
                    " is not declared (include its header)");
  return __r;
}
/// \p __lead, then the elements of \p __r.
template <class _Dp, class _Rg>
__lazy_t<_Dp, ::std::vector<info>>
__infos(::std::initializer_list<info> __lead, _Rg &&__r) {
  __lazy_t<_Dp, ::std::vector<info>> __v(__lead);
  for (info __x : __r)
    __v.push_back(__x);
  return __v;
}
/// std::<__t><__a...>, a variable template: its value.
template <class _Dp>
bool __substitute_bool(const char *__t,
                       const __lazy_t<_Dp, ::std::vector<info>> &__a) {
  return extract<__lazy_t<_Dp, bool>>(
      substitute(__std_template<_Dp>(__t), __a));
}
/// std::<__t><__a...>, an alias template: the type, dealiased.
template <class _Dp>
info __substitute_type(const char *__t,
                       const __lazy_t<_Dp, ::std::vector<info>> &__a) {
  return dealias(substitute(__std_template<_Dp>(__t), __a));
}

template <class _Dp = void> bool is_default_constructible_type(info __t) {
  return is_constructible_type(__t, __lazy_t<_Dp, ::std::vector<info>>());
}
template <class _Dp = void> bool is_copy_constructible_type(info __t) {
  __lazy_t<_Dp, info> __u = __t;
  return is_constructible_type(
      __u, ::std::vector<info>{add_lvalue_reference(add_const(__u))});
}
template <class _Dp = void> bool is_move_constructible_type(info __t) {
  __lazy_t<_Dp, info> __u = __t;
  return is_constructible_type(
      __u, ::std::vector<info>{add_rvalue_reference(__u)});
}
template <class _Dp = void>
bool is_trivially_default_constructible_type(info __t) {
  return is_trivially_constructible_type(
      __t, __lazy_t<_Dp, ::std::vector<info>>());
}
template <class _Dp = void>
bool is_trivially_copy_constructible_type(info __t) {
  __lazy_t<_Dp, info> __u = __t;
  return is_trivially_constructible_type(
      __u, ::std::vector<info>{add_lvalue_reference(add_const(__u))});
}
template <class _Dp = void>
bool is_trivially_move_constructible_type(info __t) {
  __lazy_t<_Dp, info> __u = __t;
  return is_trivially_constructible_type(
      __u, ::std::vector<info>{add_rvalue_reference(__u)});
}
template <class _Dp = void>
bool is_nothrow_default_constructible_type(info __t) {
  return is_nothrow_constructible_type(
      __t, __lazy_t<_Dp, ::std::vector<info>>());
}
template <class _Dp = void> bool is_nothrow_copy_constructible_type(info __t) {
  __lazy_t<_Dp, info> __u = __t;
  return is_nothrow_constructible_type(
      __u, ::std::vector<info>{add_lvalue_reference(add_const(__u))});
}
template <class _Dp = void> bool is_nothrow_move_constructible_type(info __t) {
  __lazy_t<_Dp, info> __u = __t;
  return is_nothrow_constructible_type(
      __u, ::std::vector<info>{add_rvalue_reference(__u)});
}

template <class _Dp = void> bool is_copy_assignable_type(info __t) {
  __lazy_t<_Dp, info> __u = __t;
  return is_assignable_type(add_lvalue_reference(__u),
                            add_lvalue_reference(add_const(__u)));
}
template <class _Dp = void> bool is_move_assignable_type(info __t) {
  __lazy_t<_Dp, info> __u = __t;
  return is_assignable_type(add_lvalue_reference(__u),
                            add_rvalue_reference(__u));
}
template <class _Dp = void> bool is_trivially_copy_assignable_type(info __t) {
  __lazy_t<_Dp, info> __u = __t;
  return is_trivially_assignable_type(add_lvalue_reference(__u),
                                      add_lvalue_reference(add_const(__u)));
}
template <class _Dp = void> bool is_trivially_move_assignable_type(info __t) {
  __lazy_t<_Dp, info> __u = __t;
  return is_trivially_assignable_type(add_lvalue_reference(__u),
                                      add_rvalue_reference(__u));
}
template <class _Dp = void> bool is_nothrow_copy_assignable_type(info __t) {
  __lazy_t<_Dp, info> __u = __t;
  return is_nothrow_assignable_type(add_lvalue_reference(__u),
                                    add_lvalue_reference(add_const(__u)));
}
template <class _Dp = void> bool is_nothrow_move_assignable_type(info __t) {
  __lazy_t<_Dp, info> __u = __t;
  return is_nothrow_assignable_type(add_lvalue_reference(__u),
                                    add_rvalue_reference(__u));
}

template <class _Dp = void>
bool is_swappable_with_type(info __dst, info __src) {
  return __substitute_bool<_Dp>("is_swappable_with_v", {__dst, __src});
}
template <class _Dp = void> bool is_swappable_type(info __t) {
  return __substitute_bool<_Dp>("is_swappable_v", {__t});
}
template <class _Dp = void>
bool is_nothrow_swappable_with_type(info __dst, info __src) {
  return __substitute_bool<_Dp>("is_nothrow_swappable_with_v", {__dst, __src});
}
template <class _Dp = void> bool is_nothrow_swappable_type(info __t) {
  return __substitute_bool<_Dp>("is_nothrow_swappable_v", {__t});
}
template <class _Dp = void> info unwrap_reference(info __t) {
  return __substitute_type<_Dp>("unwrap_reference_t", {__t});
}
template <class _Dp = void> info unwrap_ref_decay(info __t) {
  return __substitute_type<_Dp>("unwrap_ref_decay_t", {__t});
}

template <class _Rg = ::std::initializer_list<info>>
bool is_invocable_type(info __t, _Rg &&__args) {
  return __substitute_bool<_Rg>("is_invocable_v",
                                __infos<_Rg>({__t}, __args));
}
template <class _Rg = ::std::initializer_list<info>>
bool is_invocable_r_type(info __r, info __t, _Rg &&__args) {
  return __substitute_bool<_Rg>("is_invocable_r_v",
                                __infos<_Rg>({__r, __t}, __args));
}
template <class _Rg = ::std::initializer_list<info>>
bool is_nothrow_invocable_type(info __t, _Rg &&__args) {
  return __substitute_bool<_Rg>("is_nothrow_invocable_v",
                                __infos<_Rg>({__t}, __args));
}
template <class _Rg = ::std::initializer_list<info>>
bool is_nothrow_invocable_r_type(info __r, info __t, _Rg &&__args) {
  return __substitute_bool<_Rg>("is_nothrow_invocable_r_v",
                                __infos<_Rg>({__r, __t}, __args));
}
template <class _Rg = ::std::initializer_list<info>>
info common_type(_Rg &&__args) {
  return __substitute_type<_Rg>("common_type_t", __infos<_Rg>({}, __args));
}
template <class _Rg = ::std::initializer_list<info>>
info common_reference(_Rg &&__args) {
  return __substitute_type<_Rg>("common_reference_t",
                                __infos<_Rg>({}, __args));
}
template <class _Rg = ::std::initializer_list<info>>
info invoke_result(info __t, _Rg &&__args) {
  return __substitute_type<_Rg>("invoke_result_t",
                                __infos<_Rg>({__t}, __args));
}

template <class _Dp = void> ::std::size_t tuple_size(info __t) {
  return extract<__lazy_t<_Dp, ::std::size_t>>(substitute(
      __std_template<_Dp>("tuple_size_v"), ::std::vector<info>{__t}));
}
template <class _Dp = void> info tuple_element(::std::size_t __i, info __t) {
  return __substitute_type<_Dp>(
      "tuple_element_t",
      {reflect_constant(__lazy_t<_Dp, ::std::size_t>(__i)), __t});
}
template <class _Dp = void> ::std::size_t variant_size(info __t) {
  return extract<__lazy_t<_Dp, ::std::size_t>>(substitute(
      __std_template<_Dp>("variant_size_v"), ::std::vector<info>{__t}));
}
template <class _Dp = void>
info variant_alternative(::std::size_t __i, info __t) {
  return __substitute_type<_Dp>(
      "variant_alternative_t",
      {reflect_constant(__lazy_t<_Dp, ::std::size_t>(__i)), __t});
}

/// The function, class or namespace of the place of the native call
/// (scope.h), with <meta>'s messages.
template <class _Dp = void> info current_function() {
  __lazy_t<_Dp, info> __s = access_context::current<_Dp>().scope();
  if (!is_function(__s))
    throw exception("current scope does not represent a function");
  return __s;
}
template <class _Dp = void> info current_class() {
  __lazy_t<_Dp, info> __s = access_context::current<_Dp>().scope();
  if (is_function(__s) && is_class_member(__s))
    __s = parent_of(__s);
  if (!is_type(__s) || !is_class_type(__s))
    throw exception(
        "current scope does not represent a class nor a member function");
  return __s;
}
template <class _Dp = void> info current_namespace() {
  __lazy_t<_Dp, info> __s = access_context::current<_Dp>().scope();
  while (!is_namespace(__s))
    __s = parent_of(__s);
  return __s;
}

} // namespace native

// A token sequence crosses as a handle of the native call, both ways:
// the program passes ^^{ ... }, native code gets a native::token_sequence;
// native code returns one, the program gets a token_sequence it can inject.
template <class _Tp>
  requires same_as<_Tp, token_sequence>
struct wire<_Tp> {
  static consteval __lazy_t<_Tp, wire_data> to(const token_sequence &__s) {
    const char *__p = __builtin_ti_native(9, __s.__info());
    return __lazy_t<_Tp, wire_data>(__wire_read64(__p, __p + 8));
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
  static constexpr __lazy_t<_Tp, wire_data>
  to(const native::token_sequence &__s) {
    return __lazy_t<_Tp, wire_data>(__s.__info().__handle());
  }
  static constexpr native::token_sequence
  from(const __lazy_t<_Tp, wire_data> &__d) {
    return native::__handles::__sequence(
        __d.template as<unsigned long long>());
  }
};
} // namespace meta
} // namespace std

template <> struct std::hash<std::meta::native::info> {
  ::std::size_t operator()(std::meta::native::info __r) const noexcept {
    return ::std::hash<unsigned long long>()(__r.__identity());
  }
};

#endif

#endif // __CLANG_META_NATIVE_QUERY_H
