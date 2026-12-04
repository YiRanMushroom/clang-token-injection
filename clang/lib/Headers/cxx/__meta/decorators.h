/*===---- __meta/decorators.h - <meta>: decorator results ------------------===
 *
 * Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
 * See https://llvm.org/LICENSE.txt for license information.
 * SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
 *
 *===-----------------------------------------------------------------------===
 *
 * The result of a decorator '@d declaration' (-fdecorators, a project
 * extension; clang/docs/TokenInjection.rst, clang/lib/Sema/SemaDecorator.cpp):
 * one operation and the next result of the chain. The declarations, and the
 * values of decorator_action, which the compiler reads as an integer, are
 * those of the GCC implementation's <meta> (they are its protocol with the
 * compiler: 1 is not used, 9 is the internal kind of a metafunction's
 * queue_injection).
 */

#ifndef __CLANG_META_DECORATORS_H
#define __CLANG_META_DECORATORS_H

#include <__meta/core.h>
#include <__meta/substitute.h>
#include <__meta/tokens.h>

#if defined(__cpp_impl_token_injection)

namespace std {
namespace meta {

/// The operations of a decorator result.
enum class decorator_action : int {
  keep = 0,
  add_members = 2,
  define_outside = 3,
  on_finalize = 4,
  on_instantiation = 5,
  on_class_completing = 6,
  on_definition = 7,
  on_derived = 8,
  replace = 10,
  discard = 11
};

/// One operation and the rest of the chain (a reflection of a constant
/// decorator_result, null at the end). Structural, so that the chain can be
/// made with reflect_constant. Decorators run on the entity while it is open
/// and every operation takes effect at once.
struct decorator_result {
  decorator_action kind = decorator_action::keep;
  info tokens = {}; // add_members, define_outside, replace
  info metafn = {}; // on_finalize, on_instantiation, ...
  info next = {};
  info ns = {}; // define_outside: the namespace, or null

  /// This result with __r (and its chain) at the end of its chain.
  consteval decorator_result with_next(decorator_result __r) const {
    decorator_result __c = *this;
    __c.next = __c.next == info{}
                   ? reflect_constant(__r)
                   : reflect_constant(
                         extract<decorator_result>(__c.next).with_next(__r));
    return __c;
  }
};

/// Nothing more to do.
consteval decorator_result keep() { return decorator_result{}; }

/// For a class being defined: the tokens are parsed at once as member
/// declarations at the end of its member-specification, so the next
/// decorator sees the new members.
consteval decorator_result add_members(token_sequence __ts) {
  return decorator_result{decorator_action::add_members, __ts.__info(), {},
                          {}};
}

/// The tokens are injected after the declaration, into the namespace __ns
/// or, if it is null, into the namespace that encloses the declaration (the
/// outermost class).
consteval decorator_result define_outside(token_sequence __ts,
                                          info __ns = {}) {
  return decorator_result{decorator_action::define_outside, __ts.__info(),
                          {}, {}, __ns};
}

/// The metafunction runs on the entity once it is final: after the
/// declaration (for a member: when the outermost enclosing class is
/// complete); for a class after it is complete. It may return void.
consteval decorator_result on_finalize(info __metafn) {
  return decorator_result{decorator_action::on_finalize, {}, __metafn, {}};
}

/// For a class template (a decorator before the template-head): the
/// metafunction runs on each specialization while it is open.
consteval decorator_result on_instantiation(info __metafn) {
  return decorator_result{decorator_action::on_instantiation, {}, __metafn,
                          {}};
}

/// For a decorator of a class definition or of a member: the metafunction
/// runs in the work queue of the class, before the class is completed.
consteval decorator_result on_class_completing(info __metafn) {
  return decorator_result{decorator_action::on_class_completing, {},
                          __metafn, {}};
}

/// The metafunction runs on the final entity when it gets its definition.
consteval decorator_result on_definition(info __metafn) {
  return decorator_result{decorator_action::on_definition, {}, __metafn, {}};
}

/// For a class: every class defined afterwards that has it as a base runs
/// the metafunction with a reflection of the derived class in its work
/// queue.
consteval decorator_result on_derived(info __metafn) {
  return decorator_result{decorator_action::on_derived, {}, __metafn, {}};
}

/// Only as the result of a decorator of the declaration itself: the
/// declaration is discarded and the tokens are parsed in its place.
consteval decorator_result replace(token_sequence __ts) {
  return decorator_result{decorator_action::replace, __ts.__info(), {}, {}};
}

/// The decorated entity is processed completely; then its name is unbound
/// from its scope.
consteval decorator_result discard() {
  return decorator_result{decorator_action::discard, {}, {}, {}};
}

#if defined(__cpp_impl_metaclass)
/// The declaration of the decorated entity \p __r as written after its
/// decorators: while its decorators run, what has been parsed (a class
/// through its closing brace, a function or variable through its
/// declarator); afterwards the whole declaration. Throws for an entity that
/// was not decorated.
consteval token_sequence declaration_tokens_of(info __r) {
  return token_sequence(__token_tag(), __builtin_ti_token_reflection(9, __r));
}
#endif // defined(__cpp_impl_metaclass)

} // namespace meta
} // namespace std

#endif // defined(__cpp_impl_token_injection)

#endif // __CLANG_META_DECORATORS_H
