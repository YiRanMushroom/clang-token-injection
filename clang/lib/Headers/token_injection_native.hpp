//===--- token_injection_native.hpp - C++ layer of the native interface ---===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// C++ layer for native metafunctions with the structured interface.
//
// Built only on token_injection_native.h: the boundary to the compiler
// stays the C table and integer handles; nothing here crosses it.  C++17,
// no dependency on <meta> or on the compiler that builds the library.
//
//   (a) gtl::native::info, gtl::native::token, gtl::native::token_sequence wrap handles; free
//       functions with the names and semantics of std::meta
//       (identifier_of, type_of, members_of, is_class_type, ...); building
//       with  seq += "text"  (lexed, no preprocessing) and  seq += info
//       (an entity token).
//   (b) gtl::native::typed: handles whose kind says what they reflect and offers
//       only the queries that make sense for it, kinds composed from
//       abilities, checked narrowing with try_into<K>() (in the style of
//       metalib).
//
// A native function:
//
//   extern "C" tin_result my_macro (const tin_api *api, tin_seq args,
//                                   tin_seq *result)
//   {
//     return gtl::native::run (api, args, result, [] (gtl::native::token_sequence in) {
//       gtl::native::token_sequence out;
//       ...
//       return out;
//     });
//   }
//
// Version 3 adds gtl::native::invoke (info fn, args...) (call by reflection),
// gtl::native::extract<T>, gtl::native::reflect_constant<T>, gtl::native::substitute (t, {...}),
// and wire types (gtl::native::is_wire; token_injection_wire.hpp): class values
// that cross the boundary as lists (invoke arguments and results,
// gtl::native::value_of<T> (token), gtl::native::append_value).
//
// gtl::native::run checks the version of the table, makes the API current for the
// call, and turns a C++ exception (gtl::native::exception for a failed query) into
// { false, message }, which the compiler throws as std::meta::exception.

#ifndef TOKEN_INJECTION_NATIVE_HPP
#define TOKEN_INJECTION_NATIVE_HPP

#include "token_injection_native.h"

#include <cstdint>
#include <initializer_list>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace gtl::native {

class exception : public std::runtime_error
{
public:
  using std::runtime_error::runtime_error;
};

namespace detail {

inline thread_local const tin_api *current = nullptr;

inline const tin_api &
api ()
{
  if (!current)
    throw exception ("tin: no structured native call is running");
  return *current;
}

[[noreturn]] inline void
fail (const char *what)
{
  const char *e = api ().last_error ();
  throw exception (e ? e : what);
}

inline std::string_view
str (const char *s, const char *what)
{
  if (!s)
    fail (what);
  return s;
}

} // namespace detail

// ---------------------------------------------------------------------------
// (a) Handles and std::meta names.

/// A reflection.  The null info (handle 0) is what token::entity gives for
/// a token that is not an entity token.
class info
{
  tin_info h_ = 0;

public:
  info () = default;
  explicit info (tin_info h) : h_ (h) { }
  tin_info handle () const { return h_; }
  explicit operator bool () const { return h_ != 0; }
  /// The compiler gives equal reflections the same handle within a call,
  /// so this is == on std::meta::info.
  friend bool operator== (info a, info b) { return a.h_ == b.h_; }
  friend bool operator!= (info a, info b) { return a.h_ != b.h_; }
};

inline std::string_view
identifier_of (info r)
{ return detail::str (detail::api ().identifier_of (r.handle ()), "identifier_of"); }

inline std::string_view
display_string_of (info r)
{ return detail::str (detail::api ().display_string_of (r.handle ()), "display_string_of"); }

inline bool has_identifier (info r) { return detail::api ().has_identifier (r.handle ()); }
inline bool is_type (info r) { return detail::api ().is_type (r.handle ()); }
inline bool is_class_type (info r) { return detail::api ().is_class_type (r.handle ()); }
inline bool is_namespace (info r) { return detail::api ().is_namespace (r.handle ()); }
inline bool is_function (info r) { return detail::api ().is_function (r.handle ()); }
inline bool is_variable (info r) { return detail::api ().is_variable (r.handle ()); }
inline bool is_nonstatic_data_member (info r)
{ return detail::api ().is_nonstatic_data_member (r.handle ()); }
inline bool is_class_member (info r) { return detail::api ().is_class_member (r.handle ()); }

namespace detail {

inline info
info_or_throw (tin_info h, const char *what)
{
  if (!h)
    fail (what);
  return info (h);
}

inline std::vector<info>
members (uint32_t (*f) (tin_info, tin_info *, uint32_t), info r,
         const char *what)
{
  uint32_t n = f (r.handle (), nullptr, 0);
  if (n == UINT32_MAX)
    fail (what);
  std::vector<tin_info> hs (n);
  f (r.handle (), hs.data (), n);
  std::vector<info> out;
  out.reserve (n);
  for (tin_info h : hs)
    out.push_back (info (h));
  return out;
}

} // namespace detail

inline info type_of (info r)
{ return detail::info_or_throw (detail::api ().type_of (r.handle ()), "type_of"); }
inline info parent_of (info r)
{ return detail::info_or_throw (detail::api ().parent_of (r.handle ()), "parent_of"); }
inline info dealias (info r)
{ return detail::info_or_throw (detail::api ().dealias (r.handle ()), "dealias"); }

/// Access is unchecked (what std::meta::access_context::unchecked() gives).
inline std::vector<info> members_of (info r)
{ return detail::members (detail::api ().members_of, r, "members_of"); }
inline std::vector<info> nonstatic_data_members_of (info r)
{
  return detail::members (detail::api ().nonstatic_data_members_of, r,
                          "nonstatic_data_members_of");
}

/// The values of std::meta::token_kind.
enum class token_kind
{ identifier, keyword, literal, punctuator, annotation, unknown };

class token
{
  tin_token h_ = 0;

public:
  token () = default;
  explicit token (tin_token h) : h_ (h) { }
  tin_token handle () const { return h_; }

  token_kind kind () const
  {
    int32_t k = detail::api ().token_kind (h_);
    if (k < 0)
      detail::fail ("token_kind");
    return static_cast<token_kind> (k);
  }
  /// The spelling of an ordinary token; nothing for a bound element.
  std::optional<std::string_view> spelling () const
  {
    if (const char *s = detail::api ().token_spelling (h_))
      return std::string_view (s);
    return std::nullopt;
  }
  /// The reflection behind an entity token; the null info otherwise.
  info entity () const { return info (detail::api ().token_entity (h_)); }
  /// The constant of a value token as text; nothing otherwise.
  std::optional<std::string_view> value_text () const
  {
    if (const char *s = detail::api ().token_value_text (h_))
      return std::string_view (s);
    return std::nullopt;
  }
};

class token_sequence
{
  tin_seq h_;

public:
  /// A new, empty sequence.
  token_sequence () : h_ (detail::api ().seq_new ()) { }
  explicit token_sequence (tin_seq h) : h_ (h) { }
  tin_seq handle () const { return h_; }

  std::size_t size () const { return detail::api ().seq_size (h_); }
  bool empty () const { return size () == 0; }
  token operator[] (std::size_t i) const
  {
    tin_token t = detail::api ().seq_at (h_, static_cast<uint32_t> (i));
    if (!t)
      detail::fail ("seq_at");
    return token (t);
  }

  class iterator
  {
    const token_sequence *s_;
    std::size_t i_;

  public:
    iterator (const token_sequence *s, std::size_t i) : s_ (s), i_ (i) { }
    token operator* () const { return (*s_)[i_]; }
    iterator &operator++ () { ++i_; return *this; }
    bool operator!= (const iterator &o) const { return i_ != o.i_; }
    bool operator== (const iterator &o) const { return i_ == o.i_; }
  };
  iterator begin () const { return iterator (this, 0); }
  iterator end () const { return iterator (this, size ()); }

  /// Text, lexed without preprocessing.
  token_sequence &operator+= (const char *text)
  {
    if (!detail::api ().seq_append_text (h_, text))
      detail::fail ("seq_append_text");
    return *this;
  }
  token_sequence &operator+= (const std::string &text)
  { return *this += text.c_str (); }
  token_sequence &operator+= (std::string_view text)
  { return *this += std::string (text); }
  /// An entity token for the reflection.
  token_sequence &operator+= (info r)
  {
    if (!detail::api ().seq_append_entity (h_, r.handle ()))
      detail::fail ("seq_append_entity");
    return *this;
  }
  /// Tokens as they are (bound elements stay bound elements).
  token_sequence &operator+= (const token_sequence &o)
  {
    if (!detail::api ().seq_append_seq (h_, o.h_))
      detail::fail ("seq_append_seq");
    return *this;
  }
  token_sequence &operator+= (token t)
  {
    if (!detail::api ().seq_append_token (h_, t.handle ()))
      detail::fail ("seq_append_token");
    return *this;
  }
};

// ---------------------------------------------------------------------------
// Version 2: invoke (any std::meta function), diagnostics at a token,
// dependencies.

namespace detail {

inline const tin_api &
api2 (const char *what)
{
  const tin_api &a = api ();
  if (a.version < 2)
    throw exception (std::string (what)
                     + ": needs version 2 of the structured interface");
  return a;
}

} // namespace detail

/// An access context for invoke: the values of TIN_ACCESS_*.
enum class access
{ unchecked = TIN_ACCESS_UNCHECKED, unprivileged = TIN_ACCESS_UNPRIVILEGED,
  current = TIN_ACCESS_CURRENT };

namespace detail {

inline const tin_api &
api3 (const char *what)
{
  const tin_api &a = api ();
  if (a.version < 3)
    throw exception (std::string (what)
                     + ": needs version 3 of the structured interface");
  return a;
}

} // namespace detail

/// Version 3: whether T is a wire type (to_wire, from_wire, wire_check;
/// TIN_WIRE in token_injection_wire.hpp writes them).  A wire type crosses
/// the boundary as a TIN_VALUE_LIST: gtl::native::invoke arguments and results,
/// value_of (token) and append_value.
template <class T, class = void> struct is_wire : std::false_type { };
template <class T>
struct is_wire<T, std::void_t<decltype (std::declval<const T &> ().to_wire ()),
                              decltype (T::wire_check)>>
  : std::true_type { };

namespace detail {

template <class T> struct is_std_vector : std::false_type { };
template <class T, class A>
struct is_std_vector<std::vector<T, A>> : std::true_type { };

template <class T, class = void> struct has_wire_name : std::false_type { };
template <class T>
struct has_wire_name<T, std::void_t<decltype (T::wire_name)>>
  : std::true_type { };

template <class T>
std::string
wire_name ()
{
  if constexpr (has_wire_name<T>::value)
    return std::string ("wire: ") + T::wire_name;
  else
    return "wire: a wire type";
}

inline const char *
wire_kind (const tin_value &v)
{
  switch (v.kind)
    {
    case TIN_VALUE_INFO: return "a reflection";
    case TIN_VALUE_INT: return "a signed integer";
    case TIN_VALUE_UINT: return "an unsigned integer";
    case TIN_VALUE_DOUBLE: return "a floating-point number";
    case TIN_VALUE_BOOL: return "a bool";
    case TIN_VALUE_STRING: return "a string";
    case TIN_VALUE_ARRAY: return "an array";
    case TIN_VALUE_LIST: return "a list";
    default: return "an unknown kind";
    }
}

template <class T> tin_value wire_encode (const T &v);

// Append the encoding of E to the list L.
template <class E>
void
wire_append (tin_list l, const E &e)
{
  const tin_api &a = api ();
  tin_value v {};
  std::string str;
  if constexpr (std::is_same_v<E, info>)
    { v.kind = TIN_VALUE_INFO; v.handle = e.handle (); }
  else if constexpr (std::is_same_v<E, bool>)
    { v.kind = TIN_VALUE_BOOL; v.v.i = e; }
  else if constexpr ((std::is_integral_v<E> && std::is_signed_v<E>)
                     || std::is_enum_v<E>)
    { v.kind = TIN_VALUE_INT; v.v.i = static_cast<int64_t> (e); }
  else if constexpr (std::is_integral_v<E>)
    { v.kind = TIN_VALUE_UINT; v.v.u = static_cast<uint64_t> (e); }
  else if constexpr (std::is_floating_point_v<E>)
    { v.kind = TIN_VALUE_DOUBLE; v.v.d = static_cast<double> (e); }
  else if constexpr (std::is_same_v<E, std::string>
                     || std::is_same_v<E, std::string_view>)
    {
      str = std::string (e);  // NUL-terminated; list_append copies it
      v.kind = TIN_VALUE_STRING;
      v.v.s = str.c_str ();
    }
  else if constexpr (is_std_vector<E>::value)
    {
      v.kind = TIN_VALUE_LIST;
      v.handle = a.list_new ();
      for (const auto &x : e)
        wire_append (v.handle, x);
    }
  else
    {
      static_assert (is_wire<E>::value, "not a wire element type");
      v = wire_encode (e);
    }
  if (!a.list_append (l, &v))
    fail ("list_append");
}

/// The list of the wire type value V: the check value, then the elements
/// of to_wire.
template <class T>
tin_value
wire_encode (const T &v)
{
  const tin_api &a = api3 ("wire");
  tin_value out {};
  out.kind = TIN_VALUE_LIST;
  out.handle = a.list_new ();
  wire_append (out.handle, static_cast<unsigned long long> (T::wire_check));
  std::apply ([&] (const auto &...e) { (wire_append (out.handle, e), ...); },
              v.to_wire ());
  return out;
}

template <class T> T wire_decode (const tin_value &v);

template <class E>
E
wire_elem (const tin_value &v, const std::string &where)
{
  auto want = [&] (uint32_t kind, const char *name) {
    if (v.kind != kind)
      throw exception (where + ": " + name + " expected, " + wire_kind (v)
                       + " received");
  };
  if constexpr (std::is_same_v<E, info>)
    return want (TIN_VALUE_INFO, "a reflection"), info (v.handle);
  else if constexpr (std::is_same_v<E, bool>)
    return want (TIN_VALUE_BOOL, "a bool"), v.v.i != 0;
  else if constexpr ((std::is_integral_v<E> && std::is_signed_v<E>)
                     || std::is_enum_v<E>)
    return want (TIN_VALUE_INT, "a signed integer"), static_cast<E> (v.v.i);
  else if constexpr (std::is_integral_v<E>)
    return want (TIN_VALUE_UINT, "an unsigned integer"),
           static_cast<E> (v.v.u);
  else if constexpr (std::is_floating_point_v<E>)
    return want (TIN_VALUE_DOUBLE, "a floating-point number"),
           static_cast<E> (v.v.d);
  else if constexpr (std::is_same_v<E, std::string>
                     || std::is_same_v<E, std::string_view>)
    return want (TIN_VALUE_STRING, "a string"),
           E (v.v.s ? v.v.s : "");
  else if constexpr (is_std_vector<E>::value)
    {
      want (TIN_VALUE_LIST, "a list");
      const tin_api &a = api ();
      E out;
      uint32_t n = a.list_size (v.handle);
      for (uint32_t i = 0; i < n; ++i)
        {
          tin_value x {};
          if (!a.list_at (v.handle, i, &x))
            fail ("list_at");
          out.push_back (wire_elem<typename E::value_type> (
            x, where + "[" + std::to_string (i) + "]"));
        }
      return out;
    }
  else
    {
      static_assert (is_wire<E>::value, "not a wire element type");
      want (TIN_VALUE_LIST, "a list");
      return wire_decode<E> (v);
    }
}

template <class T, class Tuple, std::size_t... I>
T
wire_build (const std::vector<tin_value> &xs, const std::string &name,
            std::index_sequence<I...>)
{
  return T::from_wire (wire_elem<std::tuple_element_t<I, Tuple>> (
    xs[I + 1], name + ": element " + std::to_string (I + 1))...);
}

/// The value of the wire type T that the list V holds: the check value
/// (unless either is 0), the number of elements and their kinds must
/// match; otherwise gtl::native::exception.
template <class T>
T
wire_decode (const tin_value &v)
{
  using Tuple = std::remove_cv_t<std::remove_reference_t<
    decltype (std::declval<const T &> ().to_wire ())>>;
  constexpr std::size_t n = std::tuple_size_v<Tuple>;
  const tin_api &a = api3 ("wire");
  std::string name = wire_name<T> ();
  if (v.kind != TIN_VALUE_LIST)
    throw exception (name + ": a list expected, " + wire_kind (v)
                     + " received");
  uint32_t got = a.list_size (v.handle);
  if (got != n + 1)
    throw exception (name + ": " + std::to_string (n + 1)
                     + " elements expected (the check value and "
                     + std::to_string (n) + " members), "
                     + std::to_string (got) + " received");
  std::vector<tin_value> xs (got);
  for (uint32_t i = 0; i < got; ++i)
    if (!a.list_at (v.handle, i, &xs[i]))
      fail ("list_at");
  if (xs[0].kind != TIN_VALUE_UINT)
    throw exception (name + ": the check value expected first, "
                     + wire_kind (xs[0]) + " received");
  unsigned long long theirs = xs[0].v.u, mine = T::wire_check;
  if (theirs && mine && theirs != mine)
    throw exception (name + ": check value " + std::to_string (theirs)
                     + " does not match " + std::to_string (mine)
                     + " (the members differ)");
  return wire_build<T, Tuple> (xs, name, std::make_index_sequence<n> ());
}

// One argument of invoke.  Strings are kept alive by the holder.
struct arg_holder
{
  std::vector<std::string> strings;

  tin_value make (info r)
  { tin_value v {}; v.kind = TIN_VALUE_INFO; v.handle = r.handle (); return v; }
  tin_value make (bool b)
  { tin_value v {}; v.kind = TIN_VALUE_BOOL; v.v.i = b; return v; }
  tin_value make (double d)
  { tin_value v {}; v.kind = TIN_VALUE_DOUBLE; v.v.d = d; return v; }
  tin_value make (access a)
  {
    tin_value v {};
    v.kind = TIN_VALUE_ACCESS;
    v.v.i = static_cast<int64_t> (a);
    return v;
  }
  tin_value make (std::string_view s)
  {
    strings.emplace_back (s);
    tin_value v {};
    v.kind = TIN_VALUE_STRING;
    v.v.s = strings.back ().c_str ();
    return v;
  }
  tin_value make (const char *s) { return make (std::string_view (s)); }
  tin_value make (const std::string &s) { return make (std::string_view (s)); }
  tin_value make (const std::vector<info> &rs)
  {
    const tin_api &a = api ();
    tin_array h = a.array_new ();
    for (info r : rs)
      a.array_append (h, r.handle ());
    tin_value v {};
    v.kind = TIN_VALUE_ARRAY;
    v.handle = h;
    return v;
  }
  template <class T, std::enable_if_t<is_wire<T>::value, int> = 0>
  tin_value make (const T &v) { return wire_encode (v); }
  template <class T,
            class = std::enable_if_t<std::is_integral_v<T>
                                     && !std::is_same_v<T, bool>>>
  tin_value make (T i)
  {
    tin_value v {};
    if constexpr (std::is_signed_v<T>)
      { v.kind = TIN_VALUE_INT; v.v.i = i; }
    else
      { v.kind = TIN_VALUE_UINT; v.v.u = i; }
    return v;
  }
};

template <class R>
R
from_value (const tin_value &v, const std::string &what)
{
  auto wrong = [&] {
    throw exception (what + ": the result has another type");
  };
  if constexpr (std::is_void_v<R>)
    return;
  else if constexpr (std::is_same_v<R, info>)
    {
      if (v.kind != TIN_VALUE_INFO)
        wrong ();
      return info (v.handle);
    }
  else if constexpr (std::is_same_v<R, bool>)
    {
      if (v.kind != TIN_VALUE_BOOL)
        wrong ();
      return v.v.i != 0;
    }
  else if constexpr (std::is_integral_v<R>)
    {
      if (v.kind == TIN_VALUE_INT)
        return static_cast<R> (v.v.i);
      if (v.kind != TIN_VALUE_UINT)
        wrong ();
      return static_cast<R> (v.v.u);
    }
  else if constexpr (std::is_floating_point_v<R>)
    {
      if (v.kind != TIN_VALUE_DOUBLE)
        wrong ();
      return static_cast<R> (v.v.d);
    }
  else if constexpr (std::is_same_v<R, std::string_view>)
    {
      if (v.kind != TIN_VALUE_STRING)
        wrong ();
      return v.v.s ? std::string_view (v.v.s) : std::string_view ();
    }
  else if constexpr (is_wire<R>::value)
    return wire_decode<R> (v);
  else
    {
      static_assert (std::is_same_v<R, std::vector<info>>,
                     "invoke: unsupported result type");
      if (v.kind != TIN_VALUE_ARRAY)
        wrong ();
      const tin_api &a = api ();
      uint32_t n = a.array_size (v.handle);
      std::vector<info> out;
      out.reserve (n);
      for (uint32_t i = 0; i < n; ++i)
        out.push_back (info (a.array_at (v.handle, i)));
      return out;
    }
}

} // namespace detail

/// std::meta::NAME (args...) through the constant evaluator, for any
/// function of <meta>.  R: info, bool, an integer type, double,
/// std::string_view or std::vector<info>.  Arguments: info, bool,
/// integers, double, strings, std::vector<info>, gtl::native::access.  A function
/// that takes an access context gets access::unchecked when none is
/// passed.  Throws gtl::native::exception with the compiler's message on failure.
template <class R, class... A>
R
invoke (const char *name, const A &...args)
{
  const tin_api &a = detail::api2 ("invoke");
  detail::arg_holder h;
  tin_value vs[sizeof...(A) + 1] = { h.make (args)... };
  tin_value out {};
  if (!a.invoke (name, vs, sizeof...(A), &out))
    detail::fail ("invoke");
  return detail::from_value<R> (out, std::string ("invoke: std::meta::")
                                     + name);
}

/// Version 3: call the function, function template (deduction from the
/// arguments) or specialization (made by substitute: explicit template
/// arguments) that FN reflects, through the constant evaluator; any
/// constexpr or consteval function, not only std::meta ones (a user's
/// function found with lookup or passed in as an entity token, a static
/// member function).  An info argument where the parameter type is not
/// std::meta::info is the value it reflects, so reflect_constant (42) can
/// stand for 42.  R as for the by-name invoke, and void; a result of
/// another structural type (an enumeration, a class) comes back as the
/// info of reflect_constant of the value, a reference result as the info
/// of reflect_object.  See invoke_info in token_injection_native.h.
template <class R, class... A>
R
invoke (info fn, const A &...args)
{
  const tin_api &a = detail::api3 ("invoke");
  detail::arg_holder h;
  tin_value vs[sizeof...(A) + 1] = { h.make (args)... };
  tin_value out {};
  if (!a.invoke_info (fn.handle (), vs, sizeof...(A), &out))
    detail::fail ("invoke");
  return detail::from_value<R> (out, "invoke");
}

// A few more std::meta names, on top of invoke.
inline bool is_public (info r) { return invoke<bool> ("is_public", r); }
inline bool is_protected (info r) { return invoke<bool> ("is_protected", r); }
inline bool is_private (info r) { return invoke<bool> ("is_private", r); }
inline bool is_static_member (info r) { return invoke<bool> ("is_static_member", r); }
inline bool is_virtual (info r) { return invoke<bool> ("is_virtual", r); }
inline bool is_pure_virtual (info r) { return invoke<bool> ("is_pure_virtual", r); }
inline bool is_const (info r) { return invoke<bool> ("is_const", r); }
inline bool is_enum_type (info r) { return invoke<bool> ("is_enum_type", r); }
inline bool is_union_type (info r) { return invoke<bool> ("is_union_type", r); }
inline bool is_template (info r) { return invoke<bool> ("is_template", r); }
inline bool is_enumerator (info r) { return invoke<bool> ("is_enumerator", r); }
inline bool has_template_arguments (info r)
{ return invoke<bool> ("has_template_arguments", r); }
inline bool has_default_member_initializer (info r)
{ return invoke<bool> ("has_default_member_initializer", r); }
inline info template_of (info r) { return invoke<info> ("template_of", r); }
inline std::vector<info> template_arguments_of (info r)
{ return invoke<std::vector<info>> ("template_arguments_of", r); }
inline std::vector<info> bases_of (info r, access ac = access::unchecked)
{ return invoke<std::vector<info>> ("bases_of", r, ac); }
inline std::vector<info> members_of (info r, access ac)
{ return invoke<std::vector<info>> ("members_of", r, ac); }
inline std::vector<info> static_data_members_of (info r,
                                                 access ac = access::unchecked)
{ return invoke<std::vector<info>> ("static_data_members_of", r, ac); }
inline std::vector<info> enumerators_of (info r)
{ return invoke<std::vector<info>> ("enumerators_of", r); }
inline std::vector<info> parameters_of (info r)
{ return invoke<std::vector<info>> ("parameters_of", r); }
inline info return_type_of (info r) { return invoke<info> ("return_type_of", r); }
inline info substitute (info tmpl, const std::vector<info> &args)
{ return invoke<info> ("substitute", tmpl, args); }
inline info substitute (info tmpl, std::initializer_list<info> args)
{ return substitute (tmpl, std::vector<info> (args)); }
inline std::size_t size_of (info r) { return invoke<std::size_t> ("size_of", r); }
/// std::meta::offset_of as the total number of bits (bytes * 8 + bits):
/// tin_value cannot carry the member_offset struct.
inline long long offset_of (info r) { return invoke<long long> ("offset_of", r); }
/// std::meta::source_location_of as "file:line:column".
inline std::string_view source_location_of (info r)
{ return invoke<std::string_view> ("source_location_of", r); }
/// The reflection of what a qualified name names, from the global
/// namespace ("::" alone is the global namespace): what ^^ns::T gives in
/// code shared between compile time and native code.
inline info lookup (const char *qualified_name)
{ return invoke<info> ("lookup", qualified_name); }
inline std::size_t alignment_of (info r)
{ return invoke<std::size_t> ("alignment_of", r); }

namespace detail {

template <class T> struct is_string_like
  : std::bool_constant<std::is_same_v<T, std::string_view>
                       || std::is_same_v<T, std::string>> { };

/// The spelling lookup accepts for an arithmetic type (version 3).
template <class T>
constexpr const char *
fundamental_name ()
{
  using U = std::remove_cv_t<T>;
  if constexpr (std::is_same_v<U, bool>) return "bool";
  else if constexpr (std::is_same_v<U, char>) return "char";
  else if constexpr (std::is_same_v<U, signed char>) return "signed char";
  else if constexpr (std::is_same_v<U, unsigned char>) return "unsigned char";
  else if constexpr (std::is_same_v<U, wchar_t>) return "wchar_t";
  else if constexpr (std::is_same_v<U, char16_t>) return "char16_t";
  else if constexpr (std::is_same_v<U, char32_t>) return "char32_t";
  else if constexpr (std::is_same_v<U, short>) return "short";
  else if constexpr (std::is_same_v<U, unsigned short>) return "unsigned short";
  else if constexpr (std::is_same_v<U, int>) return "int";
  else if constexpr (std::is_same_v<U, unsigned>) return "unsigned";
  else if constexpr (std::is_same_v<U, long>) return "long";
  else if constexpr (std::is_same_v<U, unsigned long>) return "unsigned long";
  else if constexpr (std::is_same_v<U, long long>) return "long long";
  else if constexpr (std::is_same_v<U, unsigned long long>)
    return "unsigned long long";
  else if constexpr (std::is_same_v<U, float>) return "float";
  else if constexpr (std::is_same_v<U, double>) return "double";
  else
    {
      static_assert (std::is_same_v<U, long double>,
                     "an arithmetic type or bool");
      return "long double";
    }
}

} // namespace detail

/// The reflection of the arithmetic type T (^^T), version 3.
template <class T>
info reflect_type ()
{ return lookup (detail::fundamental_name<T> ()); }

/// std::meta::reflect_constant (v) with v of exactly the type T
/// (reflect_constant<T> called by reflection), for an arithmetic T or bool:
/// extract<T> gives it back.  Version 3.
template <class T,
          class = std::enable_if_t<std::is_arithmetic_v<T>>>
info reflect_constant (T v)
{
  return invoke<info> (substitute (lookup ("std::meta::reflect_constant"),
                                   { reflect_type<T> () }), v);
}

/// std::meta::extract<T> (r) for an arithmetic T or bool, and for
/// std::string_view / std::string (extract<const char *> of a reflection
/// of a string, as reflect_constant_string makes it).  Implemented with
/// substitute and invoke by reflection (version 3).
template <class T>
T extract (info r)
{
  if constexpr (detail::is_string_like<T>::value)
    {
      info cp = invoke<info> ("add_pointer",
                              invoke<info> ("add_const", lookup ("char")));
      info ex = substitute (lookup ("std::meta::extract"), { cp });
      return T (invoke<std::string_view> (ex, r));
    }
  else
    {
      static_assert (std::is_arithmetic_v<T>,
                     "gtl::native::extract: an arithmetic type, bool or a string");
      info ex = substitute (lookup ("std::meta::extract"),
                            { reflect_type<T> () });
      return invoke<T> (ex, r);
    }
}

/// Version 3: the value of the value token T
/// (\(std::meta::wire_token (v)) or \(std::meta::reflect_constant (v)) in
/// the argument of native_call): arithmetic types and bool, or a wire type.
template <class T>
T
value_of (token t)
{
  tin_value v {};
  if (!detail::api3 ("value_of").token_value (t.handle (), &v))
    detail::fail ("value_of");
  return detail::from_value<T> (v, "value_of");
}

/// Version 3: append a value token of the type TYPE (a reflection, e.g.
/// lookup ("ns::S")) with the value V (a wire type, or arithmetic);
/// injected, it is a prvalue of TYPE.
template <class T>
void
append_value (token_sequence &s, info type, const T &v)
{
  const tin_api &a = detail::api3 ("append_value");
  detail::arg_holder h;
  tin_value x = h.make (v);
  if (!a.seq_append_value (s.handle (), type.handle (), &x))
    detail::fail ("append_value");
}

/// An exception that run() reports at a token (error_at) before failing.
class token_error : public exception
{
  token t_;

public:
  token_error (token t, const std::string &msg) : exception (msg), t_ (t) { }
  token where () const { return t_; }
};

/// Diagnostics at the token's location (where it was written in the
/// user's source).  After error_at the call fails.
inline void error_at (token t, const std::string &msg)
{ detail::api2 ("error_at").error_at (t.handle (), msg.c_str ()); }
inline void warning_at (token t, const std::string &msg)
{ detail::api2 ("warning_at").warning_at (t.handle (), msg.c_str ()); }
inline void note_at (token t, const std::string &msg)
{ detail::api2 ("note_at").note_at (t.handle (), msg.c_str ()); }

/// Add PATH to the dependency output (-MD and friends).
inline void depend_on_file (const std::string &path)
{ detail::api2 ("depend_on_file").depend_on_file (path.c_str ()); }

/// The body of a structured native function: checks that the compiler
/// provides at least version REQUIRED of the table, runs F (token_sequence
/// -> token_sequence) and stores its result, or reports the message of an
/// exception as the failure (a gtl::native::token_error is first reported at its
/// token).  Functions of a newer version check the version themselves.
template <uint32_t Required = 1, class F>
tin_result
run (const tin_api *api, tin_seq args, tin_seq *result, F &&f)
{
  static thread_local std::string message;
  if (!api || api->version < Required)
    {
      message = "the native library needs version "
                + std::to_string (Required)
                + " of the structured interface; the compiler provides "
                + std::to_string (api ? api->version : 0);
      return { false, message.c_str () };
    }
  const tin_api *saved = detail::current;
  detail::current = api;
  try
    {
      token_sequence out = f (token_sequence (args));
      *result = out.handle ();
      detail::current = saved;
      return { true, nullptr };
    }
  catch (const token_error &e)
    {
      message = e.what ();
      if (api->version >= 2)
        api->error_at (e.where ().handle (), message.c_str ());
    }
  catch (const std::exception &e)
    {
      message = e.what ();
    }
  catch (...)
    {
      message = "unknown exception in a native function";
    }
  detail::current = saved;
  return { false, message.c_str () };
}

// ---------------------------------------------------------------------------
// (b) The typed layer.

namespace typed {

/// The result of a checked operation: a value or a message.
template <class T>
class result
{
  std::optional<T> v_;
  std::string error_;

public:
  result (T v) : v_ (std::move (v)) { }
  static result failure (std::string msg)
  {
    result r;
    r.error_ = std::move (msg);
    return r;
  }
  bool has_value () const { return v_.has_value (); }
  explicit operator bool () const { return has_value (); }
  const std::string &error () const { return error_; }
  /// The value; throws gtl::native::exception with the message otherwise.
  const T &unwrap () const
  {
    if (!v_)
      throw exception (error_);
    return *v_;
  }
  T unwrap_or (T other) const { return v_ ? *v_ : other; }

private:
  result () = default;
};

template <template <class> class... Abilities>
class kind;

/// Any reflection, of no particular kind: narrow it with try_into<K>().
class handle
{
protected:
  info r_;

public:
  handle () = default;
  explicit handle (info r) : r_ (r) { }
  info get_info () const { return r_; }

  template <class K>
  result<K> try_into () const { return K::try_from (*this); }
  template <class K>
  K into () const { return try_into<K> ().unwrap (); }

  /// Reflection equality (handles are unique per reflection in a call).
  friend bool operator== (const handle &a, const handle &b)
  { return a.r_ == b.r_; }
  friend bool operator!= (const handle &a, const handle &b)
  { return a.r_ != b.r_; }
};

namespace detail {

template <template <class> class A>
struct tag { };

template <template <class> class A, template <class> class... Bs>
constexpr bool contains = (std::is_same_v<tag<A>, tag<Bs>> || ...);

template <class Ability>
void first_unmet (std::string &unmet, info r)
{
  if constexpr (!std::is_same_v<std::remove_cv_t<decltype (Ability::requirement)>,
                                std::nullptr_t>)
    if (unmet.empty () && !Ability::check (r))
      unmet = "reflection '" + std::string (display_string_of (r))
              + "' is not " + Ability::requirement;
}

} // namespace detail

/// A kind: a handle plus abilities, each a CRTP base contributing member
/// functions and, optionally, a requirement (check and requirement text).
/// A kind converts implicitly to any kind with a subset of its abilities.
template <template <class> class... Abilities>
class kind : public handle, public Abilities<kind<Abilities...>>...
{
  template <template <class> class...>
  friend class kind;
  struct unchecked { };
  kind (unchecked, info r) : handle (r) { }

public:
  kind () = default;

  template <template <class> class... Others,
            class = std::enable_if_t<(detail::contains<Abilities, Others...>
                                      && ...)>>
  kind (const kind<Others...> &other) : handle (other.get_info ()) { }

  static bool holds (info r) { return (Abilities<kind>::check (r) && ...); }

  static result<kind> try_from (const handle &h)
  {
    std::string unmet;
    (detail::first_unmet<Abilities<kind>> (unmet, h.get_info ()), ...);
    if (!unmet.empty ())
      return result<kind>::failure (unmet);
    return kind (unchecked{}, h.get_info ());
  }
  static kind from (const handle &h) { return try_from (h).unwrap (); }

  /// For K::try_from (handle) and seq += k (an entity token).
  operator info () const { return r_; }
};

template <class K>
result<K> try_make (info r) { return K::try_from (handle (r)); }
template <class K>
K make (info r) { return K::from (handle (r)); }

// Abilities.  Each is template <class Self> struct X: member functions on
// the handle, plus static check(info) and requirement (nullptr when X has
// no requirement).
namespace ability {

template <class Self> struct displayable;
template <class Self> struct identifiable;
template <class Self> struct parented;
template <class Self> struct typed_entity;
template <class Self> struct type_entity;
template <class Self> struct class_record;
template <class Self> struct class_member;
template <class Self> struct nonstatic_data;
template <class Self> struct function_entity;
template <class Self> struct namespace_entity;
template <class Self> struct accessible;

} // namespace ability

using type = kind<ability::displayable, ability::identifiable,
                  ability::parented, ability::type_entity>;
using class_type = kind<ability::displayable, ability::identifiable,
                        ability::parented, ability::type_entity,
                        ability::class_record>;
using data_member = kind<ability::displayable, ability::identifiable,
                         ability::parented, ability::typed_entity,
                         ability::class_member, ability::nonstatic_data,
                         ability::accessible>;
using member_function = kind<ability::displayable, ability::identifiable,
                             ability::parented, ability::typed_entity,
                             ability::class_member, ability::function_entity,
                             ability::accessible>;
using namespace_ = kind<ability::displayable, ability::identifiable,
                        ability::parented, ability::namespace_entity>;

namespace ability {

#define TIN_SELF (static_cast<const Self &> (*this).get_info ())

// Kinds named in the bodies below are completed later: D<K> makes the use
// dependent on Self, so it is looked at when the body is instantiated.
template <class Self, class T> struct dependent { using type = T; };
#define TIN_DEP template <class T> using D = typename dependent<Self, T>::type;

template <class Self>
struct displayable
{
  static bool check (info) { return true; }
  static constexpr std::nullptr_t requirement = nullptr;
  std::string_view get_display_string () const
  { return display_string_of (TIN_SELF); }
};

template <class Self>
struct identifiable
{
  static bool check (info) { return true; }
  static constexpr std::nullptr_t requirement = nullptr;
  bool has_identifier () const { return gtl::native::has_identifier (TIN_SELF); }
  result<std::string_view> try_get_identifier () const
  {
    if (!gtl::native::has_identifier (TIN_SELF))
      return result<std::string_view>::failure (
        "reflection '" + std::string (display_string_of (TIN_SELF))
        + "' has no identifier");
    return identifier_of (TIN_SELF);
  }
  std::string_view get_identifier () const
  { return try_get_identifier ().unwrap (); }
};

template <class Self>
struct parented
{
  static bool check (info) { return true; }
  static constexpr std::nullptr_t requirement = nullptr;
  result<handle> try_get_parent () const
  {
    tin_info p = gtl::native::detail::api ().parent_of (TIN_SELF.handle ());
    if (!p)
      return result<handle>::failure (
        "reflection '" + std::string (display_string_of (TIN_SELF))
        + "' has no parent");
    return handle (info (p));
  }
  handle get_parent () const { return try_get_parent ().unwrap (); }
};

template <class Self>
struct typed_entity
{
  TIN_DEP
  static bool check (info) { return true; }
  static constexpr std::nullptr_t requirement = nullptr;
  D<typed::type> get_type () const
  { return make<D<typed::type>> (type_of (TIN_SELF)); }
};

template <class Self>
struct type_entity
{
  TIN_DEP
  static bool check (info r) { return is_type (r); }
  static constexpr const char *requirement = "a type";
  D<typed::type> get_dealiased () const
  { return make<D<typed::type>> (dealias (TIN_SELF)); }
};

template <class Self>
struct class_record
{
  TIN_DEP
  static bool check (info r) { return is_class_type (r); }
  static constexpr const char *requirement = "a class type";
  /// Members of kind K (those for which K::holds), in declaration order.
  template <class K = handle>
  std::vector<K> get_members () const
  {
    std::vector<K> out;
    for (info m : members_of (TIN_SELF))
      if constexpr (std::is_same_v<K, handle>)
        out.push_back (handle (m));
      else if (K::holds (m))
        out.push_back (make<K> (m));
    return out;
  }
  std::vector<D<data_member>> get_data_members () const
  {
    std::vector<D<data_member>> out;
    for (info m : nonstatic_data_members_of (TIN_SELF))
      out.push_back (make<D<data_member>> (m));
    return out;
  }
};

template <class Self>
struct class_member
{
  TIN_DEP
  static bool check (info r) { return is_class_member (r); }
  static constexpr const char *requirement = "a class member";
  D<typed::class_type> get_class () const
  {
    return make<D<typed::class_type>> (parent_of (TIN_SELF));
  }
};

template <class Self>
struct nonstatic_data
{
  static bool check (info r) { return is_nonstatic_data_member (r); }
  static constexpr const char *requirement = "a non-static data member";
};

template <class Self>
struct function_entity
{
  static bool check (info r) { return is_function (r); }
  static constexpr const char *requirement = "a function";
};

template <class Self>
struct namespace_entity
{
  static bool check (info r) { return is_namespace (r); }
  static constexpr const char *requirement = "a namespace";
  template <class K = handle>
  std::vector<K> get_members () const
  {
    std::vector<K> out;
    for (info m : members_of (TIN_SELF))
      if constexpr (std::is_same_v<K, handle>)
        out.push_back (handle (m));
      else if (K::holds (m))
        out.push_back (make<K> (m));
    return out;
  }
};

template <class Self>
struct accessible
{
  static bool check (info) { return true; }
  static constexpr std::nullptr_t requirement = nullptr;
  bool is_public () const { return gtl::native::is_public (TIN_SELF); }
  bool is_protected () const { return gtl::native::is_protected (TIN_SELF); }
  bool is_private () const { return gtl::native::is_private (TIN_SELF); }
};

#undef TIN_SELF
#undef TIN_DEP

} // namespace ability
} // namespace typed
} // namespace gtl::native

#endif // TOKEN_INJECTION_NATIVE_HPP
