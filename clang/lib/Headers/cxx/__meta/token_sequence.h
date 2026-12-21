/*===---- __meta/token_sequence.h - the built-in token sequence type -------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * std::meta::token_sequence is a built-in type, like std::meta::info. The
 * compiler includes this header in every translation unit with
 * -ftoken-injection (clang/lib/Frontend/InitPreprocessor.cpp), so a literal
 * ^^{ ... }, an interpolation, a macro call and the type with its own
 * operations need no #include <meta>; nor do queue_injection and
 * std::meta::macro, which are implicitly declared. It declares no other
 * name a program may use: what else it needs has a reserved name here and
 * its public name in <meta> (punctuator, operators, decorator_result,
 * decorator_action, keep, define_outside). Only what they need is here, on
 * builtins: the classes token and token_sequence, the enumerations
 * punctuator and operators (tokens to interpolate), and what the compiler
 * calls (__tokens_literal, __interp and friends, __queue_injection). <meta>
 * names the same types and adds the rest (<__meta/tokens.h>).
 */

#ifndef __CLANG_META_TOKEN_SEQUENCE_H
#define __CLANG_META_TOKEN_SEQUENCE_H

// A system header also where the compiler includes it by its path (not
// through the include path): diagnostics name the program's line.
#pragma GCC system_header

#if defined(__cpp_impl_token_injection)

// Found next to this header, without the include path: the compiler
// includes it also under -nostdinc.
#include "operators.h"

namespace std {
namespace meta {

// std::meta::info is <meta>'s; the type itself is built in.
using __ti_info = decltype(^^int);

// The order is an interface with clang/lib/AST/Meta/MetaTokens.cpp
// (PunctuatorKinds).
enum class __punctuator {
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

// A precondition of a token function is violated: std::meta::exception
// where <meta> declares it, else the evaluation fails with the message.
[[noreturn]] consteval void __token_error(const char *__what) {
  (void)__builtin_meta_library_error(__what, __builtin_strlen(__what));
  __builtin_unreachable();
}

/// One token. P4380R1 leaves its type unspecified.
class token {
  __ti_info __r_;

public:
  /// The empty token (is_empty() true, is() false), as token_at gives at the
  /// end of the input.
  consteval token() : __r_(__builtin_ti_token_seq(1)) {}
  consteval token(__token_tag, __ti_info __r) : __r_(__r) {}

  consteval __ti_info __info() const { return __r_; }

  /// No token: what token_at gives at the end of the input.
  consteval bool is_empty() const {
    return __builtin_ti_token_query(0, __r_) == 0;
  }
  /// Whether the token is spelled __s (as display_string_of shows it); an
  /// empty token is no spelling.
  consteval bool is(const char *__s) const {
    if (is_empty())
      return false;
    const char *__t = __builtin_ti_token_text(0, __r_);
    while (*__t && *__t == *__s)
      ++__t, ++__s;
    return !*__t && !*__s;
  }
  template <class _Str>
    requires requires(const _Str &__x) {
      __x.data();
      __x.size();
    }
  consteval bool is(const _Str &__s) const {
    if (is_empty())
      return false;
    const char *__t = __builtin_ti_token_text(0, __r_);
    __SIZE_TYPE__ __i = 0, __n = __s.size();
    for (; __i != __n && __t[__i]; ++__i)
      if (__t[__i] != __s.data()[__i])
        return false;
    return __i == __n && !__t[__i];
  }

  friend consteval bool operator==(token __a, token __b) {
    return __a.__r_ == __b.__r_;
  }
};

/// A range whose begin() and end() are const token *: what an
/// initializer_list<token> is (the header cannot name it).
template <class _Rg>
inline constexpr bool __ti_token_list = requires(const _Rg &__l) {
  requires __is_same(decltype(__l.begin()), const token *);
  requires __is_same(decltype(__l.end()), const token *);
};

/// The type of ^^{ ... }.
class token_sequence {
  __ti_info __r_;

public:
  using value_type = token;
  using size_type = __SIZE_TYPE__;
  using difference_type = __PTRDIFF_TYPE__;

  static constexpr size_type npos = static_cast<size_type>(-1);

  /// A random access iterator whose elements are tokens, returned by value.
  class iterator {
    __ti_info __s_;
    difference_type __i_ = 0;

  public:
    using value_type = token;
    using difference_type = token_sequence::difference_type;
    using reference = token;
    using pointer = void;

    consteval iterator() : __s_(__builtin_ti_token_seq(1)) {}
    // constexpr: libstdc++ calls begin() from a function that is neither
    // constexpr nor consteval (ranges::__cust_access::__begin, for
    // return type deduction).
    constexpr iterator(__token_tag, __ti_info __s, difference_type __i)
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
  consteval token_sequence(__token_tag, __ti_info __r) : __r_(__r) {}

  /// One token, from a token: converts implicitly, so that the constructor
  /// below takes {t} in copy-list-initialization, while copy-initialization
  /// from a token, which would need this conversion as a second
  /// user-defined one, does not (no conversion from token).
  struct __one_token {
    token __t_;
    consteval __one_token(token __t) : __t_(__t) {}
  };
  /// token_sequence(t), token_sequence{t}, = {t}; {t1, t2, ...} below (the
  /// header has no initializer_list).
  consteval token_sequence(__one_token __o) : token_sequence() {
    *this += __o.__t_;
  }
  template <class... _Ts>
    requires(__is_same(_Ts, token) && ...)
  consteval token_sequence(token __a, token __b, _Ts... __ts)
      : token_sequence() {
    *this += __a;
    *this += __b;
    ((*this += __ts), ...);
  }

  /// The tokens of an initializer_list<token>, implicitly.
  template <class _Il>
    requires __ti_token_list<_Il>
  consteval token_sequence(_Il __il) : token_sequence() {
    for (token __t : __il)
      *this += __t;
  }

  /// The tokens of a range of tokens.
  template <class _Rg>
    requires(!__is_same(__remove_cvref(_Rg), token_sequence) &&
             !__ti_token_list<__remove_cvref(_Rg)> &&
             requires(_Rg &__r) {
               __r.begin() != __r.end();
               requires __is_same(__remove_cvref(decltype(*__r.begin())),
                                  token);
             })
  consteval explicit token_sequence(_Rg &&__rg) : token_sequence() {
    for (token __t : __rg)
      *this += __t;
  }

  consteval __ti_info __info() const { return __r_; }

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
consteval token_sequence __tokens_literal(__ti_info __r) {
  return token_sequence(__token_tag(), __r);
}

//===--------------------------------------------------------------------===//
// Interpolation: what the compiler calls for \(e), \(p...) and \(p...; sep)
// in a token sequence literal.
//===--------------------------------------------------------------------===//

/// Whether the member \p __m is a conversion function to info that is not
/// explicit.
consteval bool __is_info_conversion(__ti_info __m) {
  if (!__builtin_meta_is_conversion_function(__m) ||
      __builtin_meta_is_explicit(__m))
    return false;
  // 15: remove_cvref (__type_transform in <__meta/types.h>).
  __ti_info __ret = __builtin_meta_type_transform(
      15, __builtin_meta_return_type_of(__m));
  return __builtin_meta_dealias(__ret) == __builtin_meta_dealias(^^__ti_info);
}

/// Whether the class \p __c or a base of it declares a conversion function
/// to info that is not explicit, whatever its access.
consteval bool __has_info_conversion(__ti_info __c) {
  // Query 0: the members, 1: the direct bases (clang::meta::MemberQuery);
  // null scopes: unchecked access.
  for (unsigned __query = 0; __query != 2; ++__query) {
    __SIZE_TYPE__ __n = __builtin_meta_members_gather(
        nullptr, 0, __c, __query, __ti_info(), __ti_info());
    if (__n == 0)
      continue;
    __ti_info *__v = new __ti_info[__n];
    (void)__builtin_meta_members_gather(__v, __n, __c, __query, __ti_info(),
                                        __ti_info());
    bool __found = false;
    for (__SIZE_TYPE__ __i = 0; __i != __n && !__found; ++__i)
      __found = __query == 0
                    ? __is_info_conversion(__v[__i])
                    : __has_info_conversion(__builtin_meta_type_of(__v[__i]));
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
/// __ti_constant_value; SemaTokenInjection::CheckInterpolationOperand).
template <class _Tp>
concept __interpolable =
    __is_convertible(_Tp, token_sequence) || __is_convertible(_Tp, __ti_info) ||
    __is_same(__remove_cvref(_Tp), token) ||
    __is_same(__remove_cvref(_Tp), __operators) ||
    __is_same(__remove_cvref(_Tp), __punctuator) ||
    __interpolable_class<__remove_cvref(_Tp)>();

/// A class operand converted to a reflection, as `info r = v;` would: the
/// type is a template parameter so that a diagnostic names it
/// std::meta::info.
template <class _Info, class _Tp>
consteval _Info __interp_reflection(_Tp &__v) {
  _Info __r = __v;
  return __r;
}

/// The tokens of one interpolated operand, passed as written (an lvalue
/// stays non-const), so a class operand converts to token_sequence or info
/// as static_cast would. In this order: a token sequence gives its tokens; a
/// token itself; an operators or punctuator value its token(s); a reflection
/// (also through a conversion function that is ambiguous or not accessible:
/// the usual error of the conversion) one entity token, which is parsed as
/// the splice [: r :] where it is injected. The compiler checks every
/// operand at the call of an interpolator against __interpolable, with the
/// type the operand has as written; the last branch is reached only by an
/// operand of \(vs...) or \(vs...; sep) that passes that check but not as
/// the const lvalue those pass on (a class whose conversion function to
/// token_sequence is not const). The functions below call this one, not
/// each other: their parameters are the checked ones (__ti_constant_value),
/// and the operands are checked once, where the program interpolates them,
/// not again inside <meta>.
template <class _Tp> consteval token_sequence __interp_piece(_Tp &&__v) {
  using _Up = __remove_cvref(_Tp);
  if constexpr (__is_convertible(_Tp, token_sequence)) {
    return __v;
  } else if constexpr (__is_same(_Up, token)) {
    return token_sequence(__token_tag(), __v.__info());
  } else if constexpr (__is_same(_Up, __operators)) {
    return token_sequence(__token_tag(),
                          __builtin_ti_token_seq(6, static_cast<int>(__v)));
  } else if constexpr (__is_same(_Up, __punctuator)) {
    return token_sequence(__token_tag(),
                          __builtin_ti_token_seq(7, static_cast<int>(__v)));
  } else if constexpr (__interpolable<_Tp>) {
    __ti_info __r = __interp_reflection<__ti_info>(__v);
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
  return __interp_join(__punctuator::comma, __vs...);
}

// Implicitly declared, like the global operator new: both
// overloads of queue_injection and the macro std::meta::macro; <meta>
// has the same entities.

/// Queues the token sequence __seq for injection after the enclosing
/// consteval block, in the context of that block: the tokens are parsed as
/// if they followed the block. Allowed only in the evaluation of a consteval
/// block.
consteval void queue_injection(token_sequence __seq) {
  __builtin_ti_inject(0, __seq.__info());
}

/// Likewise, as declarations of the namespace __ns (from a decorator of a
/// class: of the class __ns).
consteval void queue_injection(__ti_info __ns, token_sequence __seq) {
  __builtin_ti_inject(1, __ns, __seq.__info());
}

/// The operations of a decorator result.
enum class __decorator_action : int {
  keep = 0,
  add_members = 2,
  define_outside = 3,
  on_finalize = 4,
  on_instantiation = 5,
  on_class_completing = 6,
  on_definition = 7,
  on_derived = 8,
  on_substitution = 9,
  replace = 10,
  discard = 11,
  then = 12
};

/// One operation and the rest of the chain (a reflection of a constant
/// decorator_result, null at the end). Structural, so that the chain can be
/// made with reflect_constant. Decorators run on the entity while it is open
/// and every operation takes effect at once.
struct __decorator_result {
  __decorator_action kind = __decorator_action::keep;
  __ti_info tokens = {}; // add_members, define_outside, replace
  __ti_info metafn = {}; // on_finalize, on_instantiation, ...
  __ti_info next = {};
  __ti_info ns = {}; // define_outside: the namespace, or null

  /// This result with __r (and its chain) at the end of its chain.
  consteval __decorator_result with_next(__decorator_result __r) const {
    __decorator_result __c = *this;
    // reflect_constant and extract (<meta>), on their builtins.
    __c.next =
        __c.next == __ti_info{}
            ? __builtin_meta_reflect_constant(__r)
            : __builtin_meta_reflect_constant(
                  __builtin_meta_extract(
                      static_cast<__decorator_result (*)()>(nullptr), __c.next)
                      .with_next(__r));
    return __c;
  }
};

/// Nothing more to do.
consteval __decorator_result __keep() { return __decorator_result{}; }

/// The tokens are injected after the declaration, into the namespace __ns
/// or, if it is null, into the namespace that encloses the declaration (the
/// outermost class).
consteval __decorator_result __define_outside(token_sequence __ts,
                                              __ti_info __ns = {}) {
  return __decorator_result{__decorator_action::define_outside, __ts.__info(),
                            {}, {}, __ns};
}

/// Declares the macro implemented by the consteval function __f (two token
/// sequences in, one out), with the call forms __form: 0 both, 1 the
/// receiver form, 2 the plain form. The macro of a static member function
/// is a member of its class.
consteval __decorator_result __declare_macro(__ti_info __f, int __form) {
  token_sequence __decl(__token_tag(),
                        __builtin_ti_token_reflection(11, __f, __form));
  // A static member function: the macro is a member of its class.
  if (__builtin_meta_is_class_member(__f)) {
    queue_injection(__builtin_meta_parent_of(__f), __decl);
    return __keep();
  }
  return __define_outside(__decl);
}
consteval __decorator_result __macro_both(__ti_info __f) {
  return __declare_macro(__f, 0);
}
consteval __decorator_result __macro_receiver(__ti_info __f) {
  return __declare_macro(__f, 1);
}
consteval __decorator_result __macro_plain(__ti_info __f) {
  return __declare_macro(__f, 2);
}

/// std::meta::macro: a macro used after '@' on a consteval function that
/// takes two token sequences and returns one; it declares the macro of the
/// same name implemented by that function. Its argument says the call
/// forms: none both, 'true' the receiver form, 'false' the plain one. Each
/// expands to the decorator above that declares those forms.
consteval token_sequence __macro_select(token_sequence, token_sequence __a) {
  if (__a.empty())
    return ^^{ @::std::meta::__macro_both };
  if (__a == ^^{ true })
    return ^^{ @::std::meta::__macro_receiver };
  if (__a == ^^{ false })
    return ^^{ @::std::meta::__macro_plain };
  __token_error("std::meta::macro takes true, false or nothing");
}
consteval macro!(...) = __macro_select;

/// The same as queue_injection(__seq) under a reserved name: what the
/// compiler calls for code waiting for an instantiation (a macro call
/// where declarations stand).
consteval void __queue_injection(token_sequence __seq) {
  __builtin_ti_inject(0, __seq.__info());
}

} // namespace meta
} // namespace std

#endif // defined(__cpp_impl_token_injection)

#endif // __CLANG_META_TOKEN_SEQUENCE_H
