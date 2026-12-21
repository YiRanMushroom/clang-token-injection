/*===---- __meta/native.h - <meta>: native compile-time code ---------------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * Native compile-time code: the metafunctions
 * native_consteval_as and native_consteval_implementation_as, and what the
 * compiler's translation needs on both sides:
 *   - in the program, a function decorated with native_consteval_as gets the
 *     body { return __builtin_ti_native_ref(0); }, which the compiler
 *     replaces by the call std::meta::__native_call<R>(parameters...): it
 *     sends the arguments through wire<P>::to and __builtin_ti_native(2) and
 *     rebuilds the result with wire<R>::from;
 *   - in the translation unit the compiler generates for a native function
 *     (clang/lib/Sema/SemaNative.cpp), the entry calls
 *     std::meta::__native_thunk with the native function, which rebuilds the
 *     arguments with wire<P>::from, calls it and sends the result back.
 */

#ifndef __CLANG_META_NATIVE_H
#define __CLANG_META_NATIVE_H

#include <__meta/decorators.h>
#include <__meta/inject.h>
#include <__meta/tokens.h>
#include <__meta/diag.h>
#include <__meta/wire.h>

#if defined(__cpp_impl_token_injection) && __has_include(<string>) &&          \
    __has_include(<cstdlib>)

#include <cstdlib>
#include <compare>
#include <cstring>
#include <exception>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeinfo>
#include <utility>
#if __has_include(<cxxabi.h>)
#include <cxxabi.h>
#endif

namespace std {
namespace meta {

// The concepts of wire.h as variables, for substitute.
template <class _Tp>
constexpr bool __wire_crosses_v = __wire_crosses<_Tp>;
template <class _Tp>
constexpr bool __wire_sendable_v = __wire_sendable<_Tp>;
template <class _Tp>
constexpr bool __wire_translated_v = __wire_translated<_Tp>;

// Whether wire<_Tp> / translate_wire<_Tp> is complete, for the messages.
template <class _Tp>
constexpr bool __wire_complete_v = requires { sizeof(wire<_Tp>); };
template <class _Tp>
constexpr bool __translate_wire_complete_v =
    requires { sizeof(translate_wire<_Tp>); };

// What is wrong with a type of a native function: the error and, when the
// cause is plain, the note; an empty error if nothing is.
template <class _Dp = void> struct __native_bad_type {
  __lazy_t<_Dp, ::std::string> __error, __note;
};

// Whether the class __c has a member named __name.
template <class _Dp = void>
consteval bool __native_has_member(info __c, string_view __name) {
  for (info __m : members_of(__c, access_context::unchecked()))
    if (has_identifier(__m) && identifier_of(__m) == __name)
      return true;
  return false;
}

// The type __r quoted, for the messages.
template <class _Dp = void>
consteval __lazy_t<_Dp, ::std::string> __native_quoted(info __r) {
  return "'" + __lazy_t<_Dp, ::std::string>(display_string_of(__r)) + "'";
}

// 'std::meta::__tmpl<__a>', for the messages.
template <class _Dp = void>
consteval __lazy_t<_Dp, ::std::string> __native_quoted_spec(const char *__tmpl,
                                                            info __a) {
  using __str = __lazy_t<_Dp, ::std::string>;
  return "'std::meta::" + __str(__tmpl) + "<" + __str(display_string_of(__a)) +
         ">'";
}

// The check of a reference or pointer type __t (__u: __t without cv on a
// pointer). It crosses only as an argument, through translate_wire: its
// value is sent, and the native code has the translated type, never the
// reference or the pointer. __read_back: a value of __t is read back, as the
// result in the program or as a parameter in native code. __error: the error
// to give if __t is wrong.
template <class _Dp>
consteval __native_bad_type<_Dp>
__native_check_indirect(info __t, info __u, bool __ref, bool __read_back,
                        const __lazy_t<_Dp, ::std::string> &__error) {
  using __str = __lazy_t<_Dp, ::std::string>;
  __native_bad_type<_Dp> __bad;
  auto __wrong = [&](__str __note) {
    __bad.__error = __error;
    __bad.__note = __note;
    return __bad;
  };
  if (__read_back)
    return __wrong(__native_quoted<_Dp>(__t) + (__ref ? " is a reference type"
                                                      : " is a pointer type"));
  if (!extract<bool>(substitute(^^__wire_translated_v, {__u})))
    return __wrong(
        extract<bool>(substitute(^^__translate_wire_complete_v, {__u}))
            ? __str()
            : __native_quoted_spec<_Dp>("translate_wire", __u) +
                  " is an incomplete type");
  return __bad;
}

// The check of wire<__u> for the type __u (cv removed): a value is written
// with wire<T>::to, and one read as itself (__needs_from) needs
// wire<T>::from too. __indirect: __u is a reference or pointer type, checked
// by __native_check_indirect. __error: the error to give if __u is wrong.
template <class _Dp>
consteval __native_bad_type<_Dp>
__native_check_wire(info __u, bool __result, bool __needs_from,
                    bool __indirect,
                    const __lazy_t<_Dp, ::std::string> &__error) {
  using __str = __lazy_t<_Dp, ::std::string>;
  __native_bad_type<_Dp> __bad;
  auto __wrong = [&](__str __note) {
    __bad.__error = __error;
    __bad.__note = __note;
    return __bad;
  };
  bool __complete = extract<bool>(substitute(^^__wire_complete_v, {__u}));
  info __w = __complete ? substitute(^^wire, {__u}) : info();
  auto __lacks = [&](const char *__m) {
    return __complete && !__native_has_member<_Dp>(__w, __m);
  };
  auto __wire = [&] { return __native_quoted_spec<_Dp>("wire", __u); };
  bool __sendable = extract<bool>(substitute(^^__wire_sendable_v, {__u}));
  if (__needs_from && __sendable &&
      !extract<bool>(substitute(^^__wire_crosses_v, {__u})))
    return __wrong(__lacks("from") ? __wire() + " has no member 'from'"
                                   : __str());
  if (!__sendable)
    return __wrong(!__complete ? __wire() + " is an incomplete type"
                   : __lacks("to") ? __wire() + " has no member 'to'"
                                   : __str());
  // An argument the native code cannot read as itself (wire<T> has no from)
  // crosses only if it is read as another type.
  if (!__result && !__needs_from && !__indirect &&
      !extract<bool>(substitute(^^__wire_crosses_v, {__u})) &&
      !extract<bool>(substitute(^^__wire_translated_v, {__u})))
    return __wrong(
        __lacks("from") &&
                !extract<bool>(substitute(^^__translate_wire_complete_v, {__u}))
            ? __wire() + " has no member 'from' and " +
                  __native_quoted_spec<_Dp>("translate_wire", __u) +
                  " is an incomplete type"
            : __str());
  return __bad;
}

// The checks both decorators make of the types of a function that is not a
// template (a template is checked when a specialization is used). A
// parameter needs only wire<T>::to (the native code may read it as another
// type, translate_wire); a result is read back with wire<T>::from. An empty
// error if __t crosses.
template <class _Dp = void>
consteval __native_bad_type<_Dp>
__native_check_type(info __t, string_view __fn, bool __result,
                    bool __needs_from) {
  using __str = __lazy_t<_Dp, ::std::string>;
  __str __error = (__result ? "cannot return value of type "
                            : "cannot pass argument of type ") +
                  __native_quoted<_Dp>(__t) +
                  (__result ? " from native function '"
                            : " to native function '") +
                  __str(__fn) + "'";
  bool __ref = is_reference_type(__t);
  info __u = __ref ? __t : remove_cv(__t);
  bool __indirect = __ref || is_pointer_type(__u);
  if (__indirect) {
    __native_bad_type<_Dp> __bad = __native_check_indirect<_Dp>(
        __t, __u, __ref, __result || __needs_from, __error);
    if (!__bad.__error.empty())
      return __bad;
  }
  return __native_check_wire<_Dp>(__u, __result, __needs_from, __indirect,
                                  __error);
}

// The errors of the types of a native function, in order, each with its
// note unless an earlier error had the same one; then the evaluation ends.
template <class _Dp = void> struct __native_type_reports {
  __lazy_t<_Dp, ::std::string> __notes;
  bool __any = false;
  consteval void __add(const __native_bad_type<_Dp> &__b) {
    if (__b.__error.empty())
      return;
    __any = true;
    bool __new = !__b.__note.empty() &&
                 __notes.find("\n" + __b.__note + "\n") == __notes.npos;
    if (__new)
      __notes += "\n" + __b.__note + "\n";
    __meta_report(__b.__error, __new ? string_view(__b.__note) : string_view());
  }
  consteval void __end() {
    if (__any)
      __meta_end();
  }
};

// The checks of the types of __f, reported together. __impl: __f is the
// native function (native_consteval_implementation), else the program's
// declaration (native_consteval).
template <class _Dp = void>
consteval void __native_check(info __f, bool __impl) {
  if (!is_function(__f))
    return; // a template, or not a function: the compiler checks
  using __str = __lazy_t<_Dp, ::std::string>;
  __str __fn = __str(display_string_of(__f));
  __native_type_reports<_Dp> __reports;
  // The native code reads the parameters and writes the result; the
  // program writes the arguments and reads the result.
  info __r = return_type_of(__f);
  if (__r != ^^void)
    __reports.__add(__native_check_type<_Dp>(__r, __fn, true, !__impl));
  for (info __p : parameters_of(__f))
    __reports.__add(
        __native_check_type<_Dp>(type_of(__p), __fn, false, __impl));
  __reports.__end();
}

// Declared here: the forwarder __native_alias injects on the native side
// names it.
template <class _Dp = void>
consteval decorator_result __native_consteval_implementation_as(info __f,
                                                              string_view);

// The decorator that makes the native side's forwarder itself native code,
// under its own name.
template <class _Dp = void>
consteval decorator_result __native_impl_self(info __f) {
  return __native_consteval_implementation_as<_Dp>(__f, "");
}

// A qualified name split at its last "::".
struct __native_qualified_name {
  string_view __ns;   // the enclosing namespace (empty: none)
  string_view __last; // the last component
};
consteval __native_qualified_name
__native_split_qualified(string_view __name) {
  auto __pos = __name.rfind("::");
  if (__pos == string_view::npos)
    return {string_view(), __name};
  return {__name.substr(0, __pos), __name.substr(__pos + 2)};
}

/// __decl inside the namespace __ns (empty: the global one), exported if
/// __exported; in braces, as __decl may begin with a decorator.
consteval token_sequence __native_in_namespace(string_view __ns,
                                               bool __exported,
                                               token_sequence __decl) {
  if (!__ns.empty())
    __decl = ^^{ namespace \(tokenize(__ns)) { \(__decl) } };
  if (__exported)
    __decl = ^^{ export { \(__decl) } };
  return __decl;
}

// The forwarder named __last of the function template __f: a function
// template with the same template parameters and parameter types that calls
// __f (the compiler writes it). With __impl, on the native side, it is
// itself native code.
template <class _Dp = void>
consteval token_sequence
__native_template_forwarder(info __f, string_view __last, bool __impl) {
  token_sequence __fwd = tokenize(::std::string_view(
      __builtin_ti_native(5, __f, __last.data(), __last.size(), __impl)));
#ifdef __cpp_impl_metaclass
  if (__impl)
    return ^^{ @(::std::meta::__native_impl_self<>) \(__fwd) };
#endif
  return __fwd;
}

// The forwarder named __last of the function __f: a function of the same
// type that calls __f. In the program it is consteval; with __impl, on the
// native side, it is itself native code ('@' is a token only with
// decorators, which a decorator calling this has).
template <class _Dp = void>
consteval token_sequence
__native_function_forwarder(info __f, string_view __last, bool __impl) {
  token_sequence __params = ^^{}, __args = ^^{};
  int __i = 0;
  for (info __p : parameters_of(__f)) {
    if (__i) {
      __params = ^^{ \(__params), };
      __args = ^^{ \(__args), };
    }
    __params = ^^{ \(__params) \(type_of(__p)) \(id("__p", __i)) };
    __args = ^^{ \(__args)
                 static_cast<\(type_of(__p)) &&>(\(id("__p", __i))) };
    ++__i;
  }
#ifdef __cpp_impl_metaclass
  if (__impl)
    return ^^{ @(::std::meta::__native_impl_self<>) inline
               \(return_type_of(__f)) \(id(__last))(\(__params)) {
                 return \(__f)(\(__args)); } };
#endif
  return ^^{ consteval \(return_type_of(__f)) \(id(__last))(\(__params)) {
               return \(__f)(\(__args)); } };
}

// Declares the qualified name __name (empty: nothing) as another name for
// the function or function template __f: one of that name that calls __f,
// exported where __f is. In the program it is a consteval function; with
// __impl, in native code, a function the compiler may call, known under
// that name.
template <class _Dp = void>
consteval void __native_alias(info __f, string_view __name, bool __impl) {
  if (__name.starts_with("::"))
    __name.remove_prefix(2);
  if (__name.empty())
    return;
  __native_qualified_name __q = __native_split_qualified(__name);
  token_sequence __decl =
      is_function(__f)
          ? __native_function_forwarder<_Dp>(__f, __q.__last, __impl)
          : __native_template_forwarder<_Dp>(__f, __q.__last, __impl);
  bool __exported = __builtin_ti_native(3, __f) != nullptr;
  queue_injection(^^::, __native_in_namespace(__q.__ns, __exported, __decl));
}

/// The decorator @native_consteval(name): __f, a consteval function or
/// function template at namespace scope declared without a body, runs the
/// native function known under __name (empty: under __f's own name).
template <class _Dp = void>
consteval decorator_result __native_consteval_as(info __f,
                                               string_view __name) {
  // Empty for __f's own qualified name: nothing more is declared.
  __name = __builtin_ti_native(0, __f, __name.data(), __name.size());
  __native_check<_Dp>(__f, false);
  set_body(__f, ^^{ { return __builtin_ti_native_ref(0); } });
  __native_alias<_Dp>(__f, __name, false);
  return {};
}

/// The decorator @native_consteval_implementation(name): __f, a function or
/// function template at namespace scope with a body, can be called from the
/// compiler as the native function known under __name (empty: under __f's
/// own name).
template <class _Dp>
consteval decorator_result
__native_consteval_implementation_as(info __f, string_view __name) {
  __name = __builtin_ti_native(1, __f, __name.data(), __name.size());
  __native_check<_Dp>(__f, true);
  __native_alias<_Dp>(__f, __name, true);
  return {};
}

/// wire<__cls> for the class __cls, known natively under __name (empty: its
/// own name); __alias: __name is also declared as an alias of __cls.
template <class _Dp = void>
consteval void __wire_define(info __cls, string_view __name, bool __alias);

/// The text of a name argument: the spellings of its tokens, joined.
consteval ::std::string __native_spellings_joined(token_sequence __a) {
  ::std::string __s;
  for (token __t : __a) {
    auto __txt = display_string_of(__t);
    __s.append(__txt.data(), __txt.size());
  }
  return __s;
}

/// The name the type _Tp is known under in native code.
template <class _Tp> consteval const char *__native_name_of_type() {
  return __builtin_ti_native_ref(3, (_Tp *)nullptr);
}

/// The name under which the type __r is known in native code: its own
/// qualified name, or the one wire_as (or @wire, implement_wire) gave it.
/// A type that does not cross is an error.
consteval string_view native_name_of(info __r) {
  if (!is_type(__r) ||
      !extract<bool>(substitute(^^__wire_crosses_v, {__r})))
    __library_error(
        (is_type(__r)
             ? "cannot get the native name of type '" +
                   ::std::string(display_string_of(__r)) +
                   "': 'std::meta::wire<" +
                   ::std::string(display_string_of(__r)) +
                   ">' does not define 'to' and 'from'"
             : ::std::string("cannot get the native name of a reflection: it "
                             "is not a type"))
            .c_str());
  return extract<const char *(*)()>(
      substitute(^^__native_name_of_type, {__r}))();
}

// A type that depends on a value: the _Dp of __wire_define for the
// specializations of a class template.
template <auto> struct __lazy_value {};

/// @wire on a class template: wire<S> for each specialization S when it is
/// formed (on_substitution). _Name: the tokens of the name given to @wire
/// (null: none); S is known natively as that name with S's template
/// arguments.
template <info _Name> consteval void __wire_specialization(info __spec) {
  ::std::string __n;
  if constexpr (_Name != info()) {
    __n = __native_spellings_joined(token_sequence(__token_tag(), _Name)) +
          "<";
    bool __first = true;
    for (info __a : template_arguments_of(__spec)) {
      if (!__first)
        __n += ", ";
      __first = false;
      // A type by the name it is known under natively, a value as written.
      if (is_type(__a))
        __n += extract<const char *(*)()>(
            substitute(^^__native_name_of_type, {__a}))();
      else
        __n += display_string_of(__a);
    }
    __n += ">";
  }
  __wire_define<__lazy_value<_Name>>(__spec, __n, false);
}

/// The decorator @wire(name) on a class, and gtl::implement_wire<T>!(name):
/// defines wire<__cls> after the class, which
/// it takes apart like a structured binding (every member public): to gives
/// the list of wire<E>::to of the elements, from gives T{ wire<E>::from(d[i])
/// ... }. __name (empty: none) is a qualified name the class is known under,
/// declared as an alias of it. On a class template, each specialization when
/// it is formed; the name declares an alias template, once.
template <class _Dp = void>
consteval decorator_result __wire_as(info __cls, string_view __name) {
  if (__name.starts_with("::"))
    __name.remove_prefix(2);
  if (is_class_template(__cls)) {
    info __n = info();
    if (!__name.empty()) {
      __native_qualified_name __q = __native_split_qualified(__name);
      bool __exported = __builtin_ti_native(3, __cls) != nullptr;
      queue_injection(
          ^^::, __native_in_namespace(
                    __q.__ns, __exported,
                    tokenize(string_view(__builtin_ti_native(
                        6, __cls, __q.__last.data(), __q.__last.size())))));
      __n = tokenize(__name).__info();
    }
    return on_substitution(
        substitute(^^__wire_specialization, {reflect_constant(__n)}));
  }
  __wire_define<_Dp>(__cls, __name, true);
  return {};
}

/// Whether the type __t is __c or a specialization with __c among its
/// template arguments, at any depth.
template <class _Dp = void>
consteval bool __wire_mentions(info __t, info __c) {
  if (dealias(__t) == dealias(__c))
    return true;
  if (!has_template_arguments(__t))
    return false;
  for (info __a : template_arguments_of(__t))
    if (is_type(__a) && __wire_mentions<_Dp>(remove_cv(__a), __c))
      return true;
  return false;
}

/// The class among __c and its bases whose direct non-static data members
/// are the elements of a structured binding of a __c (null: none has any);
/// an error where that binding is ill-formed. __top: the class given to
/// @wire; __pub: the path from __top to __c is public.
template <class _Dp = void>
consteval info __wire_binding_class(info __c, info __top, bool __pub) {
  using __str = __lazy_t<_Dp, ::std::string>;
  info __found = info();
  if (!nonstatic_data_members_of(__c, access_context::unchecked()).empty()) {
    if (!__pub)
      __meta_error("cannot define 'std::meta::wire<" +
                       __str(display_string_of(__top)) + ">'",
                   "'" + __str(display_string_of(__c)) +
                       "' is not a public base class of '" +
                       __str(display_string_of(__top)) + "'");
    __found = __c;
  }
  for (info __b : bases_of(__c, access_context::unchecked())) {
    info __r =
        __wire_binding_class<_Dp>(type_of(__b), __top, __pub && is_public(__b));
    if (__r == info())
      continue;
    if (__found != info())
      __meta_error("cannot define 'std::meta::wire<" +
                       __str(display_string_of(__top)) + ">'",
                   "'" + __str(display_string_of(__found)) + "' and '" +
                       __str(display_string_of(__r)) +
                       "' both have non-static data members");
    __found = __r;
  }
  return __found;
}

/// The initializer list of a __c for from: {} for each base, in order, the
/// elements (__elems) in the class __with that has them.
template <class _Dp = void>
consteval token_sequence __wire_init(info __c, info __with,
                                     token_sequence __elems) {
  token_sequence __r = ^^{};
  bool __first = true;
  for (info __b : bases_of(__c, access_context::unchecked())) {
    if (!__first)
      __r = ^^{ \(__r), };
    __first = false;
    __r = ^^{ \(__r) { \(__wire_init<_Dp>(type_of(__b), __with, __elems)) } };
  }
  if (__c == __with) {
    if (!__first)
      __r = ^^{ \(__r), };
    __r = ^^{ \(__r) \(__elems) };
  }
  return __r;
}

/// The checks of the member __m of the class __with, an element of wire<__cls>:
/// it has a name, it is public, and its type crosses; an error otherwise.
template <class _Dp>
consteval void __wire_check_member(info __m, info __cls, info __with) {
  using __str = __lazy_t<_Dp, ::std::string>;
  __str __cant = "cannot define 'std::meta::wire<" +
                 __str(display_string_of(__cls)) + ">'";
  if (!has_identifier(__m))
    __meta_error(__cant, "'" + __str(display_string_of(__with)) +
                             "' has an anonymous union member");
  if (!is_public(__m))
    __meta_error(__cant, "'" + __str(identifier_of(__m)) + "' is a " +
                             (is_private(__m) ? "private" : "protected") +
                             " member of '" +
                             __str(display_string_of(__with)) + "'");
  info __t = type_of(__m);
  // A type made of __cls itself (std::vector<node> in node) crosses once
  // wire<__cls> is defined: its wire<E> is instantiated in the bodies of to
  // and from.
  if (!__wire_mentions<_Dp>(remove_cv(__t), __cls) &&
      !extract<bool>(substitute(^^__wire_crosses_v, {remove_cv(__t)})))
    __meta_error(
        __cant,
        "member '" + __str(identifier_of(__m)) + "' has type '" +
            __str(display_string_of(__t)) + "', and 'std::meta::wire<" +
            __str(display_string_of(remove_cv(__t))) + ">' " +
            (extract<bool>(substitute(^^__wire_complete_v, {remove_cv(__t)}))
                 ? "does not define 'to' and 'from'"
                 : "is an incomplete type"));
}

/// The specialization wire<__cls>: to gives the list __to of the elements'
/// wire<E>::to, from initializes a __cls with the elements __from, in the
/// class __with that has them.
template <class _Dp>
consteval token_sequence
__wire_specialization_tokens(info __cls, info __with, token_sequence __to,
                             token_sequence __from) {
  return ^^{
    template <> struct \(^^::std::meta::wire)<\(__cls)> {
      static constexpr \(^^::std::meta::wire_data) to(const \(__cls) &__v) {
        return \(^^::std::meta::wire_data)::list({\(__to)});
      }
      static constexpr \(__cls) from(const \(^^::std::meta::wire_data) &__d) {
        return \(__cls){\(__wire_init<_Dp>(__cls, __with, __from))};
      }
    };
  };
}

template <class _Dp>
consteval void __wire_define(info __cls, string_view __name, bool __alias) {
  using __str = __lazy_t<_Dp, ::std::string>;
  if (!is_type(__cls) || !is_class_type(__cls))
    __meta_error("cannot define 'std::meta::wire<" +
                     __str(display_string_of(__cls)) + ">'",
                 "'" + __str(display_string_of(__cls)) +
                     "' is not a class type");
  token_sequence __to = ^^{}, __from = ^^{};
  ::std::size_t __i = 0;
  // Taken apart like a structured binding: the members may be in a base.
  info __with = __wire_binding_class<_Dp>(__cls, __cls, true);
  if (__with == info())
    __with = __cls;
  for (info __m :
       nonstatic_data_members_of(__with, access_context::unchecked())) {
    __wire_check_member<_Dp>(__m, __cls, __with);
    info __e = remove_cv(type_of(__m));
    if (__i) {
      __to = ^^{ \(__to), };
      __from = ^^{ \(__from), };
    }
    __to = ^^{ \(__to) \(^^::std::meta::wire)<\(__e)>::to(__v.\(__m)) };
    __from = ^^{ \(__from) \(^^::std::meta::wire)<\(__e)>::from(
        __d[\(reflect_constant(__i))]) };
    ++__i;
  }
  token_sequence __decl =
      __wire_specialization_tokens<_Dp>(__cls, __with, __to, __from);
  bool __exported = __builtin_ti_native(3, __cls) != nullptr;
  __builtin_ti_native(4, __cls, __name.data(), __name.size());
  if (__alias && !__name.empty()) {
    __native_qualified_name __q = __native_split_qualified(__name);
    __decl = ^^{ \(__decl) \(__native_in_namespace(
        __q.__ns, __exported, ^^{ using \(id(__q.__last)) = \(__cls); })) };
  }
  queue_injection(^^::, __decl);
}

/// The metafunctions behind @wire(name), @native_consteval(name) and
/// @native_consteval_implementation(name):
/// what the decorator does for the class or function, with the name given
/// (empty: none).
consteval decorator_result wire_as(info __cls, string_view __name) {
  return __wire_as<>(__cls, __name);
}
consteval decorator_result native_consteval_as(info __f, string_view __name) {
  return __native_consteval_as<>(__f, __name);
}
consteval decorator_result
native_consteval_implementation_as(info __f, string_view __name) {
  return __native_consteval_implementation_as<>(__f, __name);
}

// The macros written after '@':
// @wire, @wire(geo::point), @native_consteval, @native_consteval(geo::area),
// @native_consteval_implementation(...). Each expands to a decorator object
// that calls the metafunction with the name argument as a string (empty:
// none). Macros, because the name may not be declared yet.

consteval token_sequence __wire_macro(token_sequence, token_sequence __a) {
  return ^^{ @([](::std::meta::info __c) consteval {
    return ::std::meta::wire_as(
        __c, \(str_lit(__native_spellings_joined(__a))));
  }) };
}
consteval wire!(...) = __wire_macro;

consteval token_sequence __native_consteval_macro(token_sequence,
                                                  token_sequence __a) {
  return ^^{ @([](::std::meta::info __f) consteval {
    return ::std::meta::native_consteval_as(
        __f, \(str_lit(__native_spellings_joined(__a))));
  }) };
}
consteval native_consteval!(...) = __native_consteval_macro;

consteval token_sequence
__native_consteval_implementation_macro(token_sequence, token_sequence __a) {
  return ^^{ @([](::std::meta::info __f) consteval {
    return ::std::meta::native_consteval_implementation_as(
        __f, \(str_lit(__native_spellings_joined(__a))));
  }) };
}
consteval native_consteval_implementation!(...) =
    __native_consteval_implementation_macro;

// wire<T>::to and wire<T>::from on the compiler's side. An exception they
// throw (a bad_wire included) is an exception of the evaluation like any
// other, reported at the call.
template <class _Tp> consteval wire_data __native_to(const _Tp &__v) {
  return wire<_Tp>::to(__v);
}

template <class _Tp>
consteval _Tp __native_from(const __lazy_t<_Tp, wire_data> &__d) {
  return wire<_Tp>::from(__d);
}

/// A list of types, passed as an argument to give a pack.
template <class... _Ts> struct __native_types {};
/// The types that always cross: the arithmetic types and std::string. The
/// others are the complete specializations of wire<T>
/// (__builtin_ti_native_ref(4, ...)).
using __native_basic_types =
    __native_types<bool, char, signed char, unsigned char, wchar_t, char8_t,
                   char16_t, char32_t, short, unsigned short, int, unsigned,
                   long, unsigned long, long long, unsigned long long, float,
                   double, long double, ::std::string>;

/// Throws the value __d as a _Tp.
template <class _Tp>
consteval void __native_throw_as(const __lazy_t<_Tp, wire_data> &__d) {
  throw __native_from<_Tp>(__d);
}

/// An exception that crossed: thrown at the call as the type known under the
/// same name.
template <class... _Ts, class... _Us>
consteval void
__native_throw(const char *__fn, ::std::string_view __name,
               const __lazy_t<__native_types<_Ts...>, wire_data> &__d,
               __native_types<_Ts...>, __native_types<_Us...>) {
  using wire_data = __lazy_t<__native_types<_Ts...>, ::std::meta::wire_data>;
  auto __one = [&]<class _Tp>() {
    // Only a type that is read back as itself can be thrown at the call.
    if constexpr (__wire_crosses<_Tp>)
      if (::std::string_view(__builtin_ti_native_ref(3, (_Tp *)nullptr)) ==
          __name)
        throw __native_from<_Tp>(__d);
  };
  (__one.template operator()<_Ts>(), ...);
  (__one.template operator()<_Us>(), ...);
  // Any other type of the program known under that name: wire<T> is
  // instantiated now.
  info __t = __builtin_ti_native_type(0, __name.data(), __name.size());
  if (__t != info() &&
      extract<bool>(substitute(^^__wire_crosses_v, {__t})))
    extract<void (*)(const wire_data &)>(
        substitute(^^__native_throw_as, {__t}))(__d);
  __meta_error("cannot throw exception of type '" + ::std::string(__name) +
               "' out of native function '" + ::std::string(__fn) + "'");
}

/// The values of the template arguments of a function template decorated
/// with native_consteval_as that are not types or templates, in order: they
/// are sent like function arguments.
template <class... _Vp>
consteval __lazy_t<__native_types<_Vp...>, wire_data>
__native_values(const _Vp &...__v) {
  using wire_data = __lazy_t<__native_types<_Vp...>, ::std::meta::wire_data>;
  return wire_data::list({__native_to<_Vp>(__v)...});
}

// Declared here for __native_call; defined after it.
template <class _Rp, class... _Pp>
consteval _Rp __native_call_impl(const char *__fn,
                                 __lazy_t<_Rp, wire_data> __tv,
                                 const _Pp &...__a);

// The checks of __native_check for a specialization of a native function
// template, whose types are known only where it is called: whether they
// all cross. With a non-empty __fn, every wrong type is also reported at
// the call, and the evaluation ends.
template <class _Rp, class... _Pp>
consteval bool __native_spec_check(const char *__fn = "") {
  __native_type_reports<_Rp> __reports;
  bool __report = *__fn;
  bool __ok = true;
  auto __one = [&](const __native_bad_type<_Rp> &__b) {
    if (__b.__error.empty())
      return;
    __ok = false;
    if (__report)
      __reports.__add(__b);
  };
  if (^^_Rp != ^^void)
    __one(__native_check_type<_Rp>(^^_Rp, __fn, true, true));
  (__one(__native_check_type<_Rp>(^^_Pp, __fn, false, false)), ...);
  __reports.__end();
  return __ok;
}

/// The call the body of a function decorated with native_consteval_as makes
/// (the compiler writes it). __fn: the qualified name of the native
/// function, for its errors; __tv: __native_values(...) of the template
/// arguments; __a: the arguments.
template <class _Rp, class... _Pp>
consteval _Rp __native_call(const char *__fn, __lazy_t<_Rp, wire_data> __tv,
                            const _Pp &...__a) {
  // A type that does not cross: the error of a function that is not
  // a template, at the call, and nothing of its wire is instantiated.
  if constexpr (!__native_spec_check<_Rp, _Pp...>()) {
    __native_spec_check<_Rp, _Pp...>(__fn);
    // Not reached: the evaluation has ended. A return keeps the function
    // well formed.
    if constexpr (!is_void_v<_Rp>)
      return *static_cast<remove_reference_t<_Rp> *>(nullptr);
  } else {
    return __native_call_impl<_Rp>(__fn, static_cast<decltype(__tv) &&>(__tv),
                                   __a...);
  }
}

/// The native call: the compiler receives one block, the 8-byte length of
/// __tv's bytes, those bytes and the encoded list of the arguments, and
/// answers with the result's value, or the exception that left the native
/// function, which is thrown here.
template <class _Rp, class... _Pp>
consteval _Rp __native_call_impl(const char *__fn,
                                 __lazy_t<_Rp, wire_data> __tv,
                                 const _Pp &...__a) {
  using wire_data = __lazy_t<_Rp, ::std::meta::wire_data>;
  // The input, one block: the 8-byte length of __tv's bytes, those bytes and
  // the encoded list of the arguments; the native side reads it in place.
  wire_data __args = wire_data::list({__native_to<_Pp>(__a)...});
  ::std::size_t __tn = __tv.__length(), __an = __args.__length();
  __wire_address __inb = __wire_alloc(8 + __tn + __an);
  __wire_store64(__inb, __tn);
  __wire_copy(__inb + 8, __tv.__address(), __tn);
  __wire_copy(__inb + 8 + __tn, __args.__address(), __an);
  // The result: its kind, and a block of raw memory the compiler allocated.
  __wire_address __r = __wire_alloc(24);
  (void)__builtin_ti_native(2, __inb, 8 + __tn + __an, __r);
  __wire_free(__inb);
  char __kind = static_cast<char>(__wire_load64(__r));
  __wire_address __b = __wire_load64(__r + 8);
  ::std::size_t __bn = __wire_load64(__r + 16);
  __wire_free(__r);
  if (__kind == 'n') {
    // A std::meta::native::exception left the native function: its
    // message.
    ::std::string __m(__wire_view(__b, __bn));
    __wire_free(__b);
    throw exception(__m.c_str(), __builtin_ti_native_type(2));
  }
  if (__kind == 'x') {
    // The name of the exception's type (8-byte length, the name) and its
    // value.
    ::std::size_t __len = __wire_load64(__b);
    ::std::string __name(__wire_view(__b + 8, __len));
    wire_data __x = wire_data::__copy_of(__b + 8 + __len, __bn - 8 - __len);
    __wire_free(__b);
    __native_throw(__fn, __name, __x,
                   __builtin_ti_native_ref(4, (_Rp *)nullptr),
                   __native_basic_types{});
  }
  // 'v': the value.
  wire_data __d = wire_data::__copy_of(__b, __bn);
  __wire_free(__b);
  if constexpr (is_void_v<_Rp>)
    return;
  else
    return __native_from<_Rp>(__d);
}

namespace native {
class info;
class token;
class token_sequence;
class access_context;
/// Makes the handles (info, token, token_sequence, access_context) from the
/// compiler's raw values. Their constructors from raw values are private,
/// so that a program cannot make a handle the compiler did not give it.
/// Defined after the classes (native_query.h).
struct __handles {
  static constexpr info __info(unsigned long long __h) noexcept;
  static constexpr token __token(unsigned long long __h) noexcept;
  static constexpr token_sequence __sequence(unsigned long long __h) noexcept;
  static constexpr access_context __access(unsigned long long __scope,
                                           unsigned long long __cls) noexcept;
};

/// A reflection in native code, valid only during the native call in
/// which it was obtained; info{} is the null reflection. The rest of
/// std::meta::native: native_query.h.
class info {
  friend struct __handles;
  unsigned long long __h_ = 0;
  /// The low bits of a handle tell equal reflections apart (a type's
  /// spelling); comparisons and hashing leave them out.
  static constexpr int __value_bits = 21;

  constexpr explicit info(unsigned long long __h, int) noexcept : __h_(__h) {}

public:
  constexpr info() noexcept = default;
  constexpr unsigned long long __handle() const noexcept { return __h_; }
  /// What equal reflections share.
  constexpr unsigned long long __identity() const noexcept {
    return __h_ >> __value_bits;
  }
  friend constexpr bool operator==(info __a, info __b) noexcept {
    return __a.__identity() == __b.__identity();
  }
  friend constexpr auto operator<=>(info __a, info __b) noexcept {
    return __a.__identity() <=> __b.__identity();
  }
};

/// Thrown by a query that fails, and by native code: leaving a native
/// function, it is thrown at the call as a std::meta::exception with this
/// message, at where().
class exception : public ::std::exception {
  ::std::string __what_;
  info __where_;

public:
  explicit exception(::std::string __what, info __where = info())
      : __what_(static_cast<::std::string &&>(__what)), __where_(__where) {}
  const char *what() const noexcept override { return __what_.c_str(); }
  info where() const noexcept { return __where_; }
};

/// Where the calls of a native module run: in the compiler, or in the
/// helper process.
enum class execution_policy { in_process, isolated };

/// Asks that the calls of the native functions of the module whose interface
/// is being compiled run as __p says. Kept with the module's interface;
/// -fnative-calls= and -fnative-calls-override= decide whether it is granted.
consteval void request_execution_policy(execution_policy __p) {
  (void)__builtin_ti_native(15, static_cast<int>(__p));
}

/// request_execution_policy!(p): a consteval block that calls
/// request_execution_policy(p).
consteval ::std::meta::token_sequence
__request_execution_policy_macro(::std::meta::token_sequence,
                                 ::std::meta::token_sequence __a) {
  return ^^{ consteval {
    ::std::meta::native::request_execution_policy(\(__a));
  } };
}
consteval request_execution_policy!(...) = __request_execution_policy_macro;
} // namespace native

// A bad_wire on the native side, as the compiler reports it:
// "<where>\x1f<type>\x1f<message>", where is 'a' (reading an argument), 'r'
// (writing the result), 'x' (writing an exception's value) or '-' (the input
// as a whole, with no type).
struct __native_wire_error {
  ::std::string __what;
};

// The program's spelling of _Tp, for those messages.
template <class _Tp> struct __native_type_name {
  static constexpr const char *value =
      define_static_string(display_string_of(^^_Tp));
};

// wire<_Tp>::from and wire<_Tp>::to in native code, a bad_wire turned into a
// __native_wire_error (__k: what the value is, as above).
template <class _Tp>
_Tp __native_from_rt(const __lazy_t<_Tp, wire_data> &__d) {
  try {
    return wire<_Tp>::from(__d);
  } catch (const bad_wire &__e) {
    throw __native_wire_error{::std::string("a\x1f") +
                              __native_type_name<_Tp>::value + "\x1f" +
                              __e.what()};
  }
}

template <class _Tp> wire_data __native_to_rt(const _Tp &__v, char __k = 'r') {
  try {
    return wire<_Tp>::to(__v);
  } catch (const bad_wire &__e) {
    throw __native_wire_error{::std::string(1, __k) + "\x1f" +
                              __native_type_name<_Tp>::value + "\x1f" +
                              __e.what()};
  }
}

#if __cpp_rtti && defined(_MSVC_STL_VERSION)
// The record of the exception being handled (vcruntime; no header declares
// it).
extern "C" void **__cdecl __current_exception();

/// Native side, with the MSVC runtime: the type of the exception being
/// handled (null: not known). Its throw information lists the types that
/// catch it, its own type first (x64: addresses relative to the image base).
inline const type_info *__native_thrown_type() {
  struct __record {
    unsigned long __code, __flags;
    void *__next, *__address;
    unsigned long __nparams;
    unsigned long long __info[15];
  };
  struct __throw_info {
    unsigned __attributes;
    int __unwind, __forward, __catchable;
  };
  struct __catchable_type {
    unsigned __properties;
    int __type;
  };
  void **__p = __current_exception();
  const auto *__r = __p ? static_cast<const __record *>(*__p) : nullptr;
  if (!__r || __r->__code != 0xE06D7363u || __r->__nparams < 4 ||
      !__r->__info[2])
    return nullptr; // not a C++ exception
  const char *__base = reinterpret_cast<const char *>(__r->__info[3]);
  const auto *__ti =
      reinterpret_cast<const __throw_info *>(__r->__info[2]);
  const int *__array =
      reinterpret_cast<const int *>(__base + __ti->__catchable);
  if (__array[0] < 1)
    return nullptr;
  const auto *__ct =
      reinterpret_cast<const __catchable_type *>(__base + __array[1]);
  // The type descriptor is the type_info object.
  return reinterpret_cast<const type_info *>(__base + __ct->__type);
}

/// Whether the exception being handled is of type __t exactly (true when
/// that is not known).
inline bool __native_thrown_type_is(const type_info &__t) {
  const type_info *__p = __native_thrown_type();
  return !__p || *__p == __t;
}
#endif

#if __cpp_rtti && defined(_MSVC_STL_VERSION)
/// A type's name as MSVC's type_info::name() spells it,
/// "class std::vector<int,class std::allocator<int> >", without the class
/// keys.
inline ::std::string __native_without_class_keys(const ::std::string &__s) {
  ::std::string __r;
  for (::std::size_t __i = 0; __i < __s.size();) {
    bool __start =
        __i == 0 || !(__s[__i - 1] == '_' ||
                      (__s[__i - 1] >= 'a' && __s[__i - 1] <= 'z') ||
                      (__s[__i - 1] >= 'A' && __s[__i - 1] <= 'Z') ||
                      (__s[__i - 1] >= '0' && __s[__i - 1] <= '9'));
    bool __skipped = false;
    if (__start)
      for (const char *__k : {"class ", "struct ", "enum ", "union "})
        if (__s.compare(__i, ::std::strlen(__k), __k) == 0) {
          __i += ::std::strlen(__k);
          __skipped = true;
          break;
        }
    if (!__skipped)
      __r += __s[__i++];
  }
  return __r;
}
#elif __cpp_rtti && __has_include(<cxxabi.h>)
/// A demangled type's name without the module after a name attached to a
/// named module: "geo::color@nat" is demangled with "@module" or
/// "@module:partition" after it, which is not C++.
inline ::std::string
__native_without_module_suffix(const ::std::string &__s) {
  ::std::string __r;
  auto __ident = [](char __c) {
    return __c == '_' || __c == '.' || (__c >= 'a' && __c <= 'z') ||
           (__c >= 'A' && __c <= 'Z') || (__c >= '0' && __c <= '9');
  };
  for (::std::size_t __i = 0; __i < __s.size();) {
    if (__s[__i] != '@') {
      __r += __s[__i++];
      continue;
    }
    ++__i;
    while (__i < __s.size() &&
           (__ident(__s[__i]) ||
            (__s[__i] == ':' && __i + 1 < __s.size() &&
             __ident(__s[__i + 1]) && __s[__i - 1] != ':')))
      ++__i;
  }
  return __r;
}
#endif

/// Native side: the name of the type of the exception being handled, as the
/// runtime spells it (empty: not known). The compiler names it in the
/// translation unit it generates again, so that it can cross.
inline ::std::string __native_thrown_type_name() {
#if __cpp_rtti && defined(_MSVC_STL_VERSION)
  const type_info *__t = __native_thrown_type();
  if (!__t)
    return {};
  return __native_without_class_keys(__t->name());
#elif __cpp_rtti && __has_include(<cxxabi.h>)
  const type_info *__t = ::abi::__cxa_current_exception_type();
  if (!__t)
    return {};
  int __status = 0;
  char *__d = ::abi::__cxa_demangle(__t->name(), nullptr, nullptr, &__status);
  if (!__d)
    return {};
  ::std::string __s(__d);
  ::std::free(__d);
  return __native_without_module_suffix(__s);
#else
  return {};
#endif
}

/// Whether the exception __e is exactly of one of the listed types that
/// cross; if so, __res holds the type's native name (8-byte length, the
/// name) and the value, serialized.
template <class... _Ts, class... _Us, class... _Vs>
bool __native_catch(const exception_ptr &__e, ::std::string &__res,
                    __native_types<_Ts...>, __native_types<_Us...>,
                    __native_types<_Vs...>) {
  bool __done = false;
  auto __one = [&]<class _Tp>() {
    // Only a type that is read back as itself is thrown at the call (a
    // reflection or a token sequence is not thrown: its handle is valid only
    // during the call).
    if constexpr (__wire_crosses<_Tp> && !is_same_v<_Tp, info> &&
                  !is_same_v<_Tp, token_sequence>) {
      if (__done)
        return;
      try {
        ::std::rethrow_exception(__e);
      } catch (const _Tp &__x) {
        // A handler for _Tp catches what derives from it too.
#if __cpp_rtti && defined(_MSVC_STL_VERSION)
        if (!__native_thrown_type_is(typeid(_Tp)))
          return;
#elif __cpp_rtti && __has_include(<cxxabi.h>)
        const type_info *__t = ::abi::__cxa_current_exception_type();
        if (__t && *__t != typeid(_Tp))
          return;
#endif
        const char *__name = __builtin_ti_native_ref(3, (_Tp *)nullptr);
        ::std::string_view __n(__name);
        __res.clear();
        __wire_append64(__res, __n.size());
        __res.append(__n);
        __native_to_rt<_Tp>(__x, 'x').__serialize(__res);
        __done = true;
      } catch (...) {
      }
    }
  };
  (__one.template operator()<_Ts>(), ...);
  (__one.template operator()<_Us>(), ...);
  (__one.template operator()<_Vs>(), ...);
  return __done;
}

/// Native side: the value template argument __i of the serialized list
/// __p[0, __n), rebuilt with wire<_Tp>::from (in the generated translation
/// unit, a template argument of the native specialization).
template <class _Tp>
consteval _Tp __native_value(const char *__p, unsigned long long __n,
                             ::std::size_t __i) {
  using wire_data = __lazy_t<_Tp, ::std::meta::wire_data>;
  const char *__q = __p;
  wire_data __d = wire_data::__parse(__q, __p + __n);
  return wire<_Tp>::from(__d[__i]);
}

/// Native side: calls __f with each argument rebuilt from __args.
template <class _Rp, class... _Pp, ::std::size_t... _Is>
_Rp __native_invoke(_Rp (*__f)(_Pp...), const __lazy_t<_Rp, wire_data> &__args,
                    index_sequence<_Is...>) {
  return __f(__native_from_rt<_Pp>(__args[_Is])...);
}

/// In a generated unit: __native_catch of the crossing types every unit
/// with the same imports has and of the basic types, compiled once for them
/// (one object linked into each unit's library, and local to it).
#ifndef _WIN32
__attribute__((__visibility__("hidden")))
#endif
bool __native_shared_catch(const exception_ptr &__e, ::std::string &__res);

/// The exception that left a native function, when its type is not one
/// this unit catches: the compiler names its type in a unit of its own,
/// whose entry (__native_catch_pending) is given this object's address. One
/// per thread: compilations share a loaded library.
inline exception_ptr &__native_pending() {
  static thread_local exception_ptr __e;
  return __e;
}

/// Writes \p __res for the compiler (malloc'ed; freed by __native_free) and
/// returns \p __status, or 4 if the copy cannot be allocated.
inline int __native_reply(const ::std::string &__res, int __status,
                          char **__output, unsigned long long *__outn) {
  char *__buf = static_cast<char *>(::std::malloc(__res.size() + 1));
  if (!__buf)
    return 4;
  ::std::memcpy(__buf, __res.data(), __res.size());
  *__output = __buf;
  *__outn = __res.size();
  return __status;
}

/// Native side: the arguments of a native call, read in place from the
/// compiler's input [__input, __input + __n); a __native_wire_error if the
/// input is malformed or does not hold __arity of them.
template <class _Dp>
__lazy_t<_Dp, wire_data> __native_read_args(const char *__input,
                                            unsigned long long __n,
                                            ::std::size_t __arity) {
  using wire_data = __lazy_t<_Dp, ::std::meta::wire_data>;
  wire_data __args = [&] {
    try {
      return wire_data::__view(__input, __n);
    } catch (const bad_wire &__e) {
      throw __native_wire_error{::std::string("-\x1f\x1f") + __e.what()};
    }
  }();
  if (__args.size() != __arity)
    throw __native_wire_error{"-\x1f\x1fthe wire data has " +
                              ::std::to_string(__args.size()) +
                              " elements, not " + ::std::to_string(__arity)};
  return __args;
}

/// Native side, in a handler: the reply for the exception being handled,
/// which left the native function and is not a native::exception. Status 3
/// if its type crosses and this unit catches it (the types of
/// __native_shared_catch, then _Ts); else status 2, with the exception kept
/// in __native_pending(); status 1 for a bad_wire while writing its value.
template <class... _Ts>
int __native_reply_exception(::std::string &__res, __native_types<_Ts...>) {
  try {
    exception_ptr __e = ::std::current_exception();
    if (__native_shared_catch(__e, __res) ||
        __native_catch(__e, __res, __native_types<_Ts...>{},
                       __native_types<>{}, __native_types<>{}))
      return 3;
    // Status 2: the address of the kept exception (8 bytes) and its type's
    // name as the runtime spells it.
    __native_pending() = __e;
    __res.clear();
    __wire_append64(__res,
                    reinterpret_cast<__UINTPTR_TYPE__>(&__native_pending()));
    __res += __native_thrown_type_name();
    return 2;
  } catch (const __native_wire_error &__e) {
    __res = __e.__what;
    return 1;
  } catch (...) {
    __res.clear();
    return 2;
  }
}

/// Native side: the generated entry of a native function. Calls __f with
/// the arguments decoded from [__input, __input + __n) and writes the reply
/// to *__output (malloc'ed, freed by __native_free). Returns the status:
///   0  the serialized result
///   1  a bad_wire: "<where>\x1f<type>\x1f<message>" (__native_wire_error)
///   2  an exception this unit cannot name: the 8-byte address of
///      __native_pending() and the type's name as the runtime spells it
///   3  an exception whose type crosses: 8-byte name length, the name, the
///      value
///   4  the reply could not be allocated, or an exception escaped
///   5  a native::exception: the 8-byte handle of where(), then what()
/// No exception leaves it, but it is not noexcept: on Windows the compiler's
/// recovery from a crash in native code unwinds through it (longjmp), and a
/// noexcept frame would call terminate() there.
template <class _Rp, class... _Pp>
int __native_thunk(_Rp (*__f)(_Pp...), const char *__input,
                   unsigned long long __n, char **__output,
                   unsigned long long *__outn) try {
  using wire_data = __lazy_t<_Rp, ::std::meta::wire_data>;
  ::std::string __res;
  int __status = 0;
  try {
    wire_data __args =
        __native_read_args<_Rp>(__input, __n, sizeof...(_Pp));
    if constexpr (is_void_v<_Rp>) {
      __native_invoke(__f, __args, index_sequence_for<_Pp...>());
      wire_data::list({}).__serialize(__res);
    } else {
      wire_data __r = __native_to_rt<_Rp>(
          __native_invoke(__f, __args, index_sequence_for<_Pp...>()));
      __r.__serialize(__res);
    }
  } catch (const __native_wire_error &__e) {
    __status = 1;
    __res = __e.__what;
  } catch (const native::exception &__e) {
    // At the call: a std::meta::exception with the message, at where().
    __status = 5;
    __res.clear();
    __wire_append64(__res, __e.where().__handle());
    __res += __e.what();
  } catch (...) {
    // The crossing types this unit has beyond the shared ones.
    __status = __native_reply_exception(
        __res, __builtin_ti_native_ref(4, (_Rp *)nullptr, 1));
  }
  return __native_reply(__res, __status, __output, __outn);
} catch (...) {
  return 4;
}

/// The entry of the unit the compiler makes for an exception of a type the
/// native function's unit did not catch (status 2): __input is the address
/// of that exception (8 bytes); _Thrown names its type. Status 3 as from
/// __native_thunk, 1 for a bad_wire, 2 when the type does not cross.
template <class _Thrown>
int __native_catch_pending(const char *__input, unsigned long long __n,
                           char **__output, unsigned long long *__outn) try {
  unsigned long long __a = 0;
  for (unsigned __i = 0; __i < 8 && __i < __n; ++__i)
    __a |= (unsigned long long)(unsigned char)__input[__i] << (8 * __i);
  exception_ptr &__slot =
      *reinterpret_cast<exception_ptr *>(static_cast<__UINTPTR_TYPE__>(__a));
  exception_ptr __e = ::std::move(__slot);
  __slot = nullptr;
  ::std::string __res;
  int __status = 2;
  try {
    if (__native_catch(__e, __res, __native_types<>{}, __native_types<>{},
                       _Thrown{}))
      __status = 3;
    else
      __res.clear();
  } catch (const __native_wire_error &__x) {
    __status = 1;
    __res = __x.__what;
  }
  return __native_reply(__res, __status, __output, __outn);
} catch (...) {
  return 4;
}

/// Frees a reply of __native_thunk, with the C runtime that allocated it.
inline void __native_free(char *__p) noexcept { ::std::free(__p); }

} // namespace meta
} // namespace std

#endif

#endif // __CLANG_META_NATIVE_H
