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
#include <__meta/members.h>
#include <__meta/names.h>
#include <__meta/params.h>
#include <__meta/predicates.h>
#include <__meta/types.h>
#include <__meta/token_sequence.h>

#if defined(__cpp_impl_token_injection)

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

using punctuator = __punctuator;

enum class token_kind {
  identifier,
  keyword,
  literal,
  punctuator,
  annotation,
  unknown
};



template <class _CharT>
constexpr __SIZE_TYPE__ __token_strlen(const _CharT *__s) {
  // One step for char (the constant evaluator runs __builtin_strlen itself).
  if constexpr (__is_same(_CharT, char))
    return __builtin_strlen(__s);
  __SIZE_TYPE__ __n = 0;
  while (__s[__n])
    ++__n;
  return __n;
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

#if __CLANG_META_TOKENS_ITER
} // namespace meta

/// The token_sequence iterator is a random access iterator. The class is built
/// in (<__meta/token_sequence.h>, included before any header), so its
/// standard tags are given here, where <iterator> is there.
template <> struct iterator_traits<meta::token_sequence::iterator> {
  using iterator_concept = random_access_iterator_tag;
  using iterator_category = random_access_iterator_tag;
  using value_type = meta::token;
  using difference_type = meta::token_sequence::difference_type;
  using pointer = void;
  using reference = meta::token;
};

namespace meta {
#endif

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

#undef __CLANG_META_TOKENS_ITER
#undef __CLANG_META_TOKENS_VECTOR

#endif // defined(__cpp_impl_token_injection)

#endif // __CLANG_META_TOKENS_H
