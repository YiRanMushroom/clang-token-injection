/*===---- __meta/tokens.h - <meta>: token sequences (token injection) ------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * Token sequences of token injection (P4380R1 plus extensions,
 * clang/docs/TokenInjection.rst), with -ftoken-injection: token_sequence,
 * token, token_kind, punctuator, id, str_lit, tokenize, is_joint, display_string_of,
 * source_text_of, the token queries, list_builder, and what the compiler
 * calls for a token sequence literal ^^{ ... } (__tokens_literal, __interp
 * and friends).
 *
 * The compiler knows a token sequence as a reflection of a kind of its own
 * (ReflectionKind::TokenSequence); token_sequence and token are classes
 * around one such std::meta::info, and a token is a sequence of exactly one
 * token. The builtins __builtin_ti_token_seq / _query / _text take an
 * operation number first (clang/include/clang/Basic/BuiltinsTokenInjection.td;
 * evaluated in clang/lib/AST/Meta/MetaTokens.cpp).
 *
 * The preconditions documented here throw std::meta::exception (without C++
 * exceptions: a compile-time error at the caller); errors that the builtins
 * find (a bad piece for id, a value that cannot become a token) make the
 * evaluation fail with a note.
 *
 * Works with any standard library or none: initializer_list, string_view and
 * iterator support are there when the library provides them.
 */

#ifndef __CLANG_META_TOKENS_H
#define __CLANG_META_TOKENS_H

#include <__meta/core.h>
#include <__meta/exception.h>
#include <__meta/members.h>    // __has_info_conversion
#include <__meta/names.h>
#include <__meta/params.h>     // __has_info_conversion
#include <__meta/predicates.h> // __has_info_conversion
#include <__meta/types.h>      // __has_info_conversion

#if defined(__cpp_impl_token_injection)

#if __has_include(<initializer_list>)
#include <initializer_list>
#define __CLANG_META_TOKENS_IL 1
#else
#define __CLANG_META_TOKENS_IL 0
#endif
#if __has_include(<string_view>)
#include <string_view>
#endif
#if __has_include(<iterator>)
#include <iterator>
#define __CLANG_META_TOKENS_ITER 1
#else
#define __CLANG_META_TOKENS_ITER 0
#endif
#if __has_include(<vector>)
#include <vector>
#define __CLANG_META_TOKENS_VECTOR 1
#else
#define __CLANG_META_TOKENS_VECTOR 0
#endif

namespace std {
namespace meta {

enum class token_kind {
  identifier,
  keyword,
  literal,
  punctuator,
  annotation,
  unknown
};

// The order is an interface with clang/lib/AST/Meta/MetaTokens.cpp
// (PunctuatorKinds).
enum class punctuator {
  left_brace, right_brace, left_square, right_square, left_paren,
  right_paren, semicolon, colon, ellipsis, question, colon_colon, period,
  period_star, arrow, arrow_star, tilde, exclaim, plus, minus, star, slash,
  percent, caret, caret_caret, amp, pipe, equal, plus_equal, minus_equal,
  star_equal, slash_equal, percent_equal, caret_equal, amp_equal, pipe_equal,
  equal_equal, exclaim_equal, less, greater, less_equal, greater_equal,
  spaceship, amp_amp, pipe_pipe, less_less, greater_greater, less_less_equal,
  greater_greater_equal, plus_plus, minus_minus, comma, hash, hash_hash
};

class token;
class token_sequence;

struct __token_tag {};

template <class _CharT>
constexpr __SIZE_TYPE__ __token_strlen(const _CharT *__s) {
  __SIZE_TYPE__ __n = 0;
  while (__s[__n])
    ++__n;
  return __n;
}

// A precondition of a token function is violated.
[[noreturn]] consteval void __token_error(const char *__what) {
  __library_error(__what);
}

#if defined(__cpp_lib_string_view)
using __token_text = string_view;
#else
/// The text of a token without a standard library: what string_view gives
/// that the queries need (comparison by contents, data, size).
class __token_text {
  const char *__p_;
  __SIZE_TYPE__ __n_;

public:
  consteval __token_text(const char *__p)
      : __p_(__p), __n_(__builtin_strlen(__p)) {}

  consteval const char *data() const { return __p_; }
  consteval __SIZE_TYPE__ size() const { return __n_; }
  consteval bool empty() const { return __n_ == 0; }
  consteval const char *begin() const { return __p_; }
  consteval const char *end() const { return __p_ + __n_; }
  consteval char operator[](__SIZE_TYPE__ __i) const { return __p_[__i]; }

  friend consteval bool operator==(__token_text __a, __token_text __b) {
    if (__a.__n_ != __b.__n_)
      return false;
    for (__SIZE_TYPE__ __i = 0; __i != __a.__n_; ++__i)
      if (__a.__p_[__i] != __b.__p_[__i])
        return false;
    return true;
  }
};
#endif

/// One token. P4380R1 leaves its type unspecified.
class token {
  info __r_;

public:
  consteval token(__token_tag, info __r) : __r_(__r) {}

  consteval info __info() const { return __r_; }

  friend consteval bool operator==(token __a, token __b) {
    return __a.__r_ == __b.__r_;
  }
};

/// The type of ^^{ ... }.
class token_sequence {
  info __r_;

public:
  using value_type = token;
  using size_type = __SIZE_TYPE__;
  using difference_type = __PTRDIFF_TYPE__;

  static constexpr size_type npos = static_cast<size_type>(-1);

  /// A random access iterator whose elements are tokens, returned by value.
  class iterator {
    info __s_;
    difference_type __i_ = 0;

  public:
#if __CLANG_META_TOKENS_ITER
    using iterator_concept = random_access_iterator_tag;
    using iterator_category = random_access_iterator_tag;
#endif
    using value_type = token;
    using difference_type = token_sequence::difference_type;
    using reference = token;
    using pointer = void;

    consteval iterator() : __s_(__builtin_ti_token_seq(1)) {}
    // constexpr: libstdc++ calls begin() from a function that is neither
    // constexpr nor consteval (ranges::__cust_access::__begin, for
    // return type deduction).
    constexpr iterator(__token_tag, info __s, difference_type __i)
        : __s_(__s), __i_(__i) {}

    consteval token operator*() const {
      if (__i_ < 0 || __i_ >= __builtin_ti_token_query(0, __s_))
        __token_error("token_sequence iterator out of range");
      return token(__token_tag(), __builtin_ti_token_seq(3, __s_, __i_, 1));
    }
    consteval token operator[](difference_type __n) const {
      return *(*this + __n);
    }

    consteval iterator &operator++() {
      ++__i_;
      return *this;
    }
    consteval iterator operator++(int) {
      iterator __t = *this;
      ++__i_;
      return __t;
    }
    consteval iterator &operator--() {
      --__i_;
      return *this;
    }
    consteval iterator operator--(int) {
      iterator __t = *this;
      --__i_;
      return __t;
    }
    consteval iterator &operator+=(difference_type __n) {
      __i_ += __n;
      return *this;
    }
    consteval iterator &operator-=(difference_type __n) {
      __i_ -= __n;
      return *this;
    }
    friend consteval iterator operator+(iterator __it, difference_type __n) {
      return __it += __n;
    }
    friend consteval iterator operator+(difference_type __n, iterator __it) {
      return __it += __n;
    }
    friend consteval iterator operator-(iterator __it, difference_type __n) {
      return __it -= __n;
    }
    friend consteval difference_type operator-(iterator __a, iterator __b) {
      return __a.__i_ - __b.__i_;
    }
    friend consteval bool operator==(iterator __a, iterator __b) {
      return __a.__i_ == __b.__i_;
    }
    // No <=>: it needs <compare>, which may be missing.
    friend consteval bool operator<(iterator __a, iterator __b) {
      return __a.__i_ < __b.__i_;
    }
    friend consteval bool operator>(iterator __a, iterator __b) {
      return __a.__i_ > __b.__i_;
    }
    friend consteval bool operator<=(iterator __a, iterator __b) {
      return __a.__i_ <= __b.__i_;
    }
    friend consteval bool operator>=(iterator __a, iterator __b) {
      return __a.__i_ >= __b.__i_;
    }
  };
  using const_iterator = iterator;

  /// The empty sequence, as ^^{}.
  consteval token_sequence() : __r_(__builtin_ti_token_seq(1)) {}
  consteval token_sequence(__token_tag, info __r) : __r_(__r) {}

#if __CLANG_META_TOKENS_IL
  consteval token_sequence(initializer_list<token> __il) : token_sequence() {
    for (token __t : __il)
      *this += __t;
  }
#else
  /// Without <initializer_list>: token_sequence{t1, t2, ...}.
  consteval explicit token_sequence(token __t) : token_sequence() {
    *this += __t;
  }
  template <class... _Ts>
    requires(__is_same(_Ts, token) && ...)
  consteval token_sequence(token __a, token __b, _Ts... __ts)
      : token_sequence() {
    *this += __a;
    *this += __b;
    ((*this += __ts), ...);
  }
#endif

  /// The tokens of a range of tokens.
  template <class _Rg>
    requires(!__is_same(__remove_cvref(_Rg), token_sequence) &&
             requires(_Rg &__r) {
               __r.begin() != __r.end();
               requires __is_same(__remove_cvref(decltype(*__r.begin())),
                                  token);
             })
  consteval explicit token_sequence(_Rg &&__rg) : token_sequence() {
    for (token __t : __rg)
      *this += __t;
  }

  consteval info __info() const { return __r_; }

  consteval size_type size() const {
    return static_cast<size_type>(__builtin_ti_token_query(0, __r_));
  }
  consteval bool empty() const { return size() == 0; }

  constexpr iterator begin() const { return iterator(__token_tag(), __r_, 0); }
  consteval iterator end() const {
    return iterator(__token_tag(), __r_, static_cast<difference_type>(size()));
  }

  /// The element __i; throws if there is none (P4380R1 states no
  /// precondition).
  consteval token operator[](size_type __i) const {
    if (__i >= size())
      __token_error("token_sequence index out of range");
    return token(__token_tag(), __builtin_ti_token_seq(3, __r_, __i, 1));
  }
  consteval token front() const { return (*this)[0]; }
  consteval token back() const {
    if (empty())
      __token_error("token_sequence index out of range");
    return (*this)[size() - 1];
  }

  /// The tokens [__pos, __pos + __n); npos: to the end. A range that does
  /// not lie in the sequence is an error (an exception).
  consteval token_sequence subseq(size_type __pos,
                                  size_type __n = npos) const {
    if (__pos > size())
      __token_error("token_sequence::subseq position out of range");
    if (__n != npos && __n > size() - __pos)
      __token_error("token_sequence::subseq range out of range");
    return token_sequence(__token_tag(),
                          __builtin_ti_token_seq(3, __r_, __pos, __n));
  }

  // Concatenation never pastes tokens together.
  consteval token_sequence &operator+=(const token_sequence &__o) {
    __r_ = __builtin_ti_token_seq(2, __r_, __o.__r_);
    return *this;
  }
  consteval token_sequence &operator+=(token __t) {
    __r_ = __builtin_ti_token_seq(2, __r_, __t.__info());
    return *this;
  }
  consteval token_sequence operator+(const token_sequence &__o) const {
    return token_sequence(__token_tag(),
                          __builtin_ti_token_seq(2, __r_, __o.__r_));
  }
  consteval token_sequence operator+(token __t) const {
    return token_sequence(__token_tag(),
                          __builtin_ti_token_seq(2, __r_, __t.__info()));
  }
  friend consteval token_sequence operator+(token __t,
                                            const token_sequence &__s) {
    return token_sequence(__token_tag(),
                          __builtin_ti_token_seq(2, __t.__info(), __s.__r_));
  }

  /// The same tokens in the same order (TokenSequence::isIdentical).
  consteval bool operator==(const token_sequence &__o) const {
    return __r_ == __o.__r_;
  }
  /// A sequence of exactly that one token.
  consteval bool operator==(token __t) const { return __r_ == __t.__info(); }
};

/// What the compiler calls for a token sequence literal: ^^{ ... } is
/// __tokens_literal(__builtin_ti_token_seq(0, raw, __interp(e)...)).
consteval token_sequence __tokens_literal(info __r) {
  return token_sequence(__token_tag(), __r);
}

//===--------------------------------------------------------------------===//
// Pieces of id, str_lit and tokenize: strings and integers. A string is
// passed to the builtin as a pointer to its first character and its length,
// anything else as it is (the builtin rejects what is not an integer).
//===--------------------------------------------------------------------===//

template <class _Tp>
inline constexpr bool __token_char =
    __is_same(__remove_cv(_Tp), char) || __is_same(__remove_cv(_Tp), char8_t);

// Also wide, UTF-16 and UTF-32 strings: the builtin accepts them for
// str_lit only.
template <class _Tp>
inline constexpr bool __token_any_char =
    __token_char<_Tp> || __is_same(__remove_cv(_Tp), wchar_t) ||
    __is_same(__remove_cv(_Tp), char16_t) ||
    __is_same(__remove_cv(_Tp), char32_t);

template <class _Tp>
inline constexpr bool __token_cstring =
    (__is_pointer(__decay(_Tp)) && !__is_class(_Tp) &&
     __token_any_char<__remove_pointer(__decay(_Tp))>);

template <class _Tp>
inline constexpr bool __token_string_object =
    __is_class(_Tp) && requires(const _Tp &__s) {
      __s.size();
      requires __is_pointer(decltype(__s.data())) &&
                   __token_any_char<__remove_pointer(decltype(__s.data()))>;
    };

template <int _Op, unsigned _Raw, class... _As>
consteval info __token_pieces_next(const _As &...__as);

// The first argument is the next raw piece; after the other raw pieces come
// the pieces converted so far. Each step moves one converted piece to the
// end, so that the order is kept.
template <int _Op, unsigned _Raw, class _A, class... _As>
consteval info __token_pieces(const _A &__a, const _As &...__as) {
  if constexpr (__token_string_object<_A>) {
    return __token_pieces_next<_Op, _Raw - 1>(__as..., __a.data(),
                                              __a.size());
  } else if constexpr (__token_cstring<_A>) {
    const auto *__p =
        static_cast<const __remove_pointer(__decay(_A)) *>(__a);
    __SIZE_TYPE__ __n = __p ? __token_strlen(__p) : 0;
    return __token_pieces_next<_Op, _Raw - 1>(__as..., __p, __n);
  } else {
    return __token_pieces_next<_Op, _Raw - 1>(__as..., __a);
  }
}

template <int _Op, unsigned _Raw, class... _As>
consteval info __token_pieces_next(const _As &...__as) {
  if constexpr (_Raw == 0)
    return __builtin_ti_token_seq(_Op, __as...);
  else
    return __token_pieces<_Op, _Raw>(__as...);
}

template <int _Op, class... _Ts>
consteval info __token_from_pieces(const _Ts &...__pieces) {
  return __token_pieces_next<_Op, sizeof...(_Ts)>(__pieces...);
}

/// One identifier token: the pieces (strings and integers, a string first)
/// concatenated, integers in decimal. Not a keyword.
template <class... _Ts> consteval token id(const _Ts &...__pieces) {
  return token(__token_tag(), __token_from_pieces<8>(__pieces...));
}

/// One string literal token holding the pieces concatenated.
template <class... _Ts> consteval token str_lit(const _Ts &...__pieces) {
  return token(__token_tag(), __token_from_pieces<9>(__pieces...));
}

template <class _Tp, _Tp... _Is> struct __token_index_seq {};

/// tokenize's text pieces [_Begin, _End): one text, lexed once.
template <__SIZE_TYPE__ _Begin, __SIZE_TYPE__ _End, class... _Ts>
consteval token_sequence __tokenize_text(const _Ts &...__pieces) {
  if constexpr (_Begin == _End)
    return token_sequence();
  else
    return []<__SIZE_TYPE__... _Is>(
               __token_index_seq<__SIZE_TYPE__, _Is...>, const _Ts &...__p) {
      return token_sequence(__token_tag(),
                            __token_from_pieces<10>(__p...[_Begin + _Is]...));
    }(__make_integer_seq<__token_index_seq, __SIZE_TYPE__, _End - _Begin>(),
           __pieces...);
}

/// tokenize from piece _Index on; the text pieces since _Begin are not lexed
/// yet. A reflection piece ends them: they are lexed, the reflection becomes
/// the token \(r) inserts, and the pieces after it start a new text.
template <__SIZE_TYPE__ _Begin, __SIZE_TYPE__ _Index, class... _Ts>
consteval token_sequence __tokenize_from(const _Ts &...__pieces) {
  if constexpr (_Index == sizeof...(_Ts))
    return __tokenize_text<_Begin, _Index>(__pieces...);
  else if constexpr (__is_same(__remove_cvref(_Ts...[_Index]), info))
    return __tokenize_text<_Begin, _Index>(__pieces...) +
           token_sequence(__token_tag(),
                          __builtin_ti_token_seq(5, __pieces...[_Index])) +
           __tokenize_from<_Index + 1, _Index + 1>(__pieces...);
  else
    return __tokenize_from<_Begin, _Index + 1>(__pieces...);
}

/// The tokens of the pieces concatenated, lexed once, without preprocessing.
/// A piece may be a reflection: it becomes one token, the one \(r) inserts,
/// standing between the tokens of the text around it and never joining them.
template <class... _Ts>
consteval token_sequence tokenize(const _Ts &...__pieces) {
  if constexpr ((__is_same(__remove_cvref(_Ts), info) || ...))
    return __tokenize_from<0, 0>(__pieces...);
  else
    return token_sequence(__token_tag(), __token_from_pieces<10>(__pieces...));
}

//===--------------------------------------------------------------------===//
// Text
//===--------------------------------------------------------------------===//

/// The tokens with a space where the source had one or where two tokens
/// would otherwise join; entity tokens as ^^ and the entity, value tokens as
/// their value.
consteval __token_text display_string_of(const token_sequence &__s) {
  return __token_text(__builtin_ti_token_text(0, __s.__info()));
}
consteval __token_text display_string_of(token __t) {
  return __token_text(__builtin_ti_token_text(0, __t.__info()));
}

/// The tokens as the dumps print them: on several lines, indented per block,
/// entity tokens followed by /*entity*/ and value tokens by /*value*/. For
/// people; the form may change.
consteval __token_text pretty_string_of(const token_sequence &__s) {
  return __token_text(__builtin_ti_token_text(1, __s.__info()));
}

/// The text of a sequence as it is written in the source. The sequence has
/// to be one piece of source text: all of its tokens written in one file, in
/// order and with nothing left out, none of them made by interpolation, by
/// tokenize, str_lit or id. Throws std::meta::exception otherwise. An empty
/// sequence has the text "".
consteval __token_text source_text_of(const token_sequence &__s) {
  const char *__p = __builtin_ti_token_text(4, __s.__info());
  if (!__p)
    __token_error("the token sequence is not one piece of source text");
  return __token_text(__p);
}

//===--------------------------------------------------------------------===//
// Diagnostics at tokens
//===--------------------------------------------------------------------===//

/// A diagnostic at the first token of the sequence or token, where it was
/// written (a token of a ^^{ } literal or of a macro argument), otherwise at
/// the evaluation. Reported only by a constant evaluation that reports its
/// diagnostics. error_at makes the program ill-formed and the evaluation goes
/// on, so that several errors can be reported; warning_at is
/// -Wmeta-diagnostics.
consteval void error_at(const token_sequence &__t, __token_text __msg) {
  (void)__builtin_ti_token_seq(14, __t.__info(), 0, __msg.data(),
                               __msg.size());
}
consteval void warning_at(const token_sequence &__t, __token_text __msg) {
  (void)__builtin_ti_token_seq(14, __t.__info(), 1, __msg.data(),
                               __msg.size());
}
consteval void note_at(const token_sequence &__t, __token_text __msg) {
  (void)__builtin_ti_token_seq(14, __t.__info(), 2, __msg.data(),
                               __msg.size());
}
consteval void error_at(token __t, __token_text __msg) {
  (void)__builtin_ti_token_seq(14, __t.__info(), 0, __msg.data(),
                               __msg.size());
}
consteval void warning_at(token __t, __token_text __msg) {
  (void)__builtin_ti_token_seq(14, __t.__info(), 1, __msg.data(),
                               __msg.size());
}
consteval void note_at(token __t, __token_text __msg) {
  (void)__builtin_ti_token_seq(14, __t.__info(), 2, __msg.data(),
                               __msg.size());
}
/// A note at the first token of \p __t whose text is pretty_string_of(__t):
/// shows a sequence a macro made and where its tokens come from.
consteval void note_at(const token_sequence &__t) {
  note_at(__t, pretty_string_of(__t));
}

//===--------------------------------------------------------------------===//
// Token queries
//===--------------------------------------------------------------------===//

consteval token_kind token_kind_of(token __t) {
  return static_cast<token_kind>(__builtin_ti_token_query(1, __t.__info()));
}

/// The operator a token is: a single-token operator (also an alternative
/// token), new, delete or co_await.
consteval operators operator_of(token __t) {
  long __v = __builtin_ti_token_query(2, __t.__info());
  if (__v == 0)
    __token_error("token is not an operator");
  return static_cast<operators>(__v);
}

/// The punctuator a token is; a digraph or alternative token gives the
/// punctuator of its primary spelling.
consteval punctuator punctuator_of(token __t) {
  long __v = __builtin_ti_token_query(3, __t.__info());
  if (__v < 0)
    __token_error("token is not a punctuator");
  return static_cast<punctuator>(__v);
}

/// The spelling of an identifier token.
consteval __token_text identifier_of(token __t) {
  if (token_kind_of(__t) != token_kind::identifier)
    __token_error("token is not an identifier");
  return __token_text(__builtin_ti_token_text(2, __t.__info()));
}

/// The primary spelling of a punctuator.
// A template, so that in native code std::meta::native::symbol_of (found
// along with this one by argument-dependent lookup on the enumeration) is
// chosen (4.4).
template <class = void> consteval __token_text symbol_of(punctuator __p) {
  return __token_text(__builtin_ti_token_text(3, static_cast<int>(__p)));
}

/// Whether __t is an entity token (made by interpolating a reflection, \(r);
/// interpolating a constant reflection, \(reflect_constant(42)), gives one
/// too) or a value token.
consteval bool is_entity_token(token __t) {
  return __builtin_ti_token_query(4, __t.__info());
}
consteval bool is_value_token(token __t) {
  return __builtin_ti_token_query(5, __t.__info());
}

/// Whether __t is directly followed by the next token of the sequence it was
/// taken from, with no whitespace or comment between: what tells `>` `>`
/// written together from `> >` (a `>>` is one token). From the source for
/// tokens written there, from the string for tokenize; false across a `+`
/// join and around an interpolated token.
consteval bool is_joint(token __t) {
  return __builtin_ti_token_query(8, __t.__info());
}

/// The reflection behind an entity token.
consteval info entity_of(token __t) {
  if (!is_entity_token(__t))
    __token_error("the token is not an entity token");
  return __builtin_ti_token_seq(11, __t.__info());
}

/// The value of a value token, as reflect_constant gives it.
consteval info constant_of(token __t) {
  if (!is_value_token(__t))
    __token_error("the token is not a value token");
  return __builtin_ti_token_seq(12, __t.__info());
}

//===--------------------------------------------------------------------===//
// Interpolation: what the compiler calls for \(e), \(p...) and \(p...; sep)
// in a token sequence literal.
//===--------------------------------------------------------------------===//

/// Whether the class \p __c or a base of it declares a conversion function
/// to info that is not explicit, whatever its access (as in the GCC
/// implementation's <meta>).
consteval bool __has_info_conversion(info __c) {
  // Query 0: the members, 1: the direct bases (clang::meta::MemberQuery);
  // null scopes: unchecked access.
  for (unsigned __query = 0; __query != 2; ++__query) {
    __SIZE_TYPE__ __n =
        __builtin_meta_members_gather(nullptr, 0, __c, __query, info(), info());
    if (__n == 0)
      continue;
    info *__v = new info[__n];
    (void)__builtin_meta_members_gather(__v, __n, __c, __query, info(), info());
    bool __found = false;
    for (__SIZE_TYPE__ __i = 0; __i != __n && !__found; ++__i)
      __found = __query == 0 ? is_conversion_function(__v[__i]) &&
                                   !is_explicit(__v[__i]) &&
                                   dealias(remove_cvref(return_type_of(
                                       __v[__i]))) == dealias(^^info)
                             : __has_info_conversion(type_of(__v[__i]));
    delete[] __v;
    if (__found)
      return true;
  }
  return false;
}

/// Whether _Up is a class with a conversion function to info (a part of
/// __interpolable: __has_info_conversion is asked of classes only).
template <class _Up> consteval bool __interpolable_class() {
  if constexpr (__is_class(_Up))
    return __has_info_conversion(^^_Up);
  else
    return false;
}

/// What the interpolator \(v) takes, _Tp deduced as for a forwarding
/// reference: a token sequence (inserted), one token (token, operators,
/// punctuator) or a reflection (info, or a class with a conversion function
/// to info, whatever its access or ambiguity: the conversion is what the
/// interpolation means, and it gives the usual error). Nothing else: a value
/// is inserted as \(std::meta::reflect_constant(v)), a string as
/// \(std::meta::str_lit(s)). The compiler checks the operands of every
/// interpolator call against this concept where the call is built and again
/// where a template is instantiated (the parameters marked
/// __ti_constant_value; SemaTokenInjection::CheckInterpolationOperand), as
/// the GCC implementation does.
template <class _Tp>
concept __interpolable =
    __is_convertible(_Tp, token_sequence) || __is_convertible(_Tp, info) ||
    __is_same(__remove_cvref(_Tp), token) ||
    __is_same(__remove_cvref(_Tp), operators) ||
    __is_same(__remove_cvref(_Tp), punctuator) ||
    __interpolable_class<__remove_cvref(_Tp)>();

/// The tokens of one interpolated operand, passed as written (an lvalue
/// stays non-const), so a class operand converts to token_sequence or info
/// as static_cast would. In this order: a token sequence gives its tokens; a
/// token itself; an operators or punctuator value its token(s); a reflection
/// (also through a conversion function that is ambiguous or not accessible:
/// the usual error of the conversion, as in the GCC implementation) one
/// entity token, which is parsed as the splice [: r :] where it is injected.
/// The compiler rejects every other operand at the call of an interpolator
/// (see __interpolable), so the last branch is not reached. The functions
/// below call this one, not each other: their parameters are the checked
/// ones (__ti_constant_value), and the operands are checked once, where the
/// program interpolates them, not again inside <meta>.
template <class _Tp> consteval token_sequence __interp_piece(_Tp &&__v) {
  using _Up = __remove_cvref(_Tp);
  if constexpr (__is_convertible(_Tp, token_sequence)) {
    return __v;
  } else if constexpr (__is_same(_Up, token)) {
    return token_sequence(__token_tag(), __v.__info());
  } else if constexpr (__is_same(_Up, operators)) {
    return token_sequence(__token_tag(),
                          __builtin_ti_token_seq(6, static_cast<int>(__v)));
  } else if constexpr (__is_same(_Up, punctuator)) {
    return token_sequence(__token_tag(),
                          __builtin_ti_token_seq(7, static_cast<int>(__v)));
  } else if constexpr (__interpolable<_Tp>) {
    info __r = __v;
    return token_sequence(__token_tag(), __builtin_ti_token_seq(5, __r));
  } else {
    __token_error("\\( ) takes a token sequence, a token or a reflection; "
                  "insert a value with \\(std::meta::reflect_constant(v))");
  }
}

/// The pieces separated by sep (evaluated once).
template <class _Sep, class... _Ts>
consteval token_sequence __interp_join(const _Sep &__sep,
                                       const _Ts &...__vs) {
  token_sequence __r;
  if constexpr (sizeof...(_Ts) != 0) {
    token_sequence __s = __interp_piece(__sep);
    bool __first = true;
    auto __add = [&](token_sequence __piece) {
      if (!__first)
        __r += __s;
      __first = false;
      __r += __piece;
    };
    (__add(__interp_piece(__vs)), ...);
  }
  return __r;
}

/// \(v), ${v}, $v.
template <class _Tp>
consteval token_sequence
__interp(_Tp &&__v __attribute__((__ti_constant_value))) {
  return __interp_piece(static_cast<_Tp &&>(__v));
}

/// \(vs...; sep): the pieces separated by sep (evaluated once).
template <class _Sep, class... _Ts>
consteval token_sequence
__interp_list(const _Sep &__sep __attribute__((__ti_constant_value)),
              const _Ts &...__vs __attribute__((__ti_constant_value))) {
  return __interp_join(__sep, __vs...);
}

/// \(vs...): the pieces separated by commas.
template <class... _Ts>
consteval token_sequence
__interp_comma(const _Ts &...__vs __attribute__((__ti_constant_value))) {
  return __interp_join(punctuator::comma, __vs...);
}

/// In the expansion of a macro call: whether the call is written with '->'
/// (obj->name!(...)); false for obj.name!(...) and name!(...).
consteval bool macro_receiver_is_arrow() {
  return __builtin_ti_macro_query(0) != 0;
}

/// Concatenation with a delimiter between the pieces that are not empty.
class list_builder {
  token_sequence __delim_;
  token_sequence __seq_;

public:
  consteval explicit list_builder(token_sequence __delim = token_sequence())
      : __delim_(__delim) {}

  consteval void operator+=(const token_sequence &__piece) {
    if (__piece.empty())
      return;
    if (!__seq_.empty())
      __seq_ += __delim_;
    __seq_ += __piece;
  }
  consteval void operator+=(token __t) {
    *this += token_sequence(__token_tag(), __t.__info());
  }

  consteval operator token_sequence() const { return __seq_; }
};

#if __CLANG_META_TOKENS_VECTOR
/// Options of split_commas.
struct split_options {
  /// Also treat < and > as brackets: every < opens one, > closes one and >>
  /// two; a > with no < open inside the same (), [] or {} is an ordinary
  /// token, and so are >=, >>= and ->.
  bool angle_brackets = false;
};

/// The pieces of \p __s between its top-level commas, without the commas:
/// none for an empty sequence, an empty last piece after a trailing comma.
/// (), [] and {} (also as digraphs) nest; a closer that matches nothing does
/// not go below the top level, and ends every < opened inside it. The splice
/// delimiters [: :] are not brackets. (Behaviour of the GCC implementation's
/// split_commas.)
consteval vector<token_sequence> split_commas(token_sequence __s,
                                              split_options __o = {}) {
  vector<token_sequence> __r;
  if (__s.empty())
    return __r;
  __r.emplace_back();
  int __depth = 0;
  vector<int> __angles; // the bracket depth of each open <
  auto __close_angle = [&] {
    if (__o.angle_brackets && !__angles.empty() && __angles.back() == __depth)
      __angles.pop_back();
  };
  for (token __t : __s) {
    // The punctuator, or -1 (not a punctuator, or [: :]).
    long __p = __builtin_ti_token_query(3, __t.__info());
    if (__p >= 0) {
      switch (static_cast<punctuator>(__p)) {
      case punctuator::left_paren:
      case punctuator::left_square:
      case punctuator::left_brace:
        ++__depth;
        break;
      case punctuator::right_paren:
      case punctuator::right_square:
      case punctuator::right_brace:
        if (__depth > 0)
          --__depth;
        while (!__angles.empty() && __angles.back() > __depth)
          __angles.pop_back();
        break;
      case punctuator::less:
        if (__o.angle_brackets)
          __angles.push_back(__depth);
        break;
      case punctuator::greater_greater:
        __close_angle();
        __close_angle();
        break;
      case punctuator::greater:
        __close_angle();
        break;
      case punctuator::comma:
        if (__depth == 0 && __angles.empty()) {
          __r.emplace_back();
          continue;
        }
        break;
      default:
        break;
      }
    }
    __r.back() += __t;
  }
  return __r;
}
#endif // __CLANG_META_TOKENS_VECTOR

/// The note "token sequence: " and the text of the token sequence (a
/// reflection of one) \p __r at the call of __report_tokens.
consteval void __report_tokens_of(info __r) {
  const char *__text = __builtin_ti_token_text(0, __r);
  constexpr char __prefix[] = "token sequence: ";
  constexpr __SIZE_TYPE__ __np = sizeof(__prefix) - 1;
  __SIZE_TYPE__ __n = __np + __builtin_strlen(__text);
  char *__msg = new char[__n];
  for (__SIZE_TYPE__ __i = 0; __i != __n; ++__i)
    __msg[__i] = __i < __np ? __prefix[__i] : __text[__i - __np];
  // Kind 0 | 16: a note at the call of the caller (__report_tokens).
  __builtin_constexpr_diag(16, "", 0, __msg, __n);
  delete[] __msg;
}

} // namespace meta
} // namespace std

/// __report_tokens(s): the GCC implementation's builtin, kept for its tests;
/// prints a token sequence, a token, or a reflection of a token sequence as a
/// note at the call. P4380R1 spells it
/// std::constexpr_print_str(display_string_of(s)).
consteval void __report_tokens(const std::meta::token_sequence &__s) {
  std::meta::__report_tokens_of(__s.__info());
}
consteval void __report_tokens(std::meta::token __t) {
  std::meta::__report_tokens_of(__t.__info());
}
consteval void __report_tokens(std::meta::info __r) {
  std::meta::__report_tokens_of(__r);
}

#undef __CLANG_META_TOKENS_IL
#undef __CLANG_META_TOKENS_ITER
#undef __CLANG_META_TOKENS_VECTOR

#endif // defined(__cpp_impl_token_injection)

#endif // __CLANG_META_TOKENS_H
