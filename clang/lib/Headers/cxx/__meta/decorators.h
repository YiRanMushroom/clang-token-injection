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
#include <__meta/exception.h>
#include <__meta/inject.h>

#if defined(__cpp_impl_token_injection)

namespace std {
namespace meta {

// <__meta/token_sequence.h> has them under reserved names (std::meta::macro
// needs them in every translation unit).
using decorator_action = __decorator_action;
using decorator_result = __decorator_result;

/// Nothing more to do.
consteval decorator_result keep() { return __keep(); }

/// The tokens are injected after the declaration, into the namespace __ns
/// or, if it is null, into the namespace that encloses the declaration (the
/// outermost class).
consteval decorator_result define_outside(token_sequence __ts,
                                          info __ns = {}) {
  return __define_outside(__ts, __ns);
}




/// For a class being defined: the tokens are parsed at once as member
/// declarations at the end of its member-specification, so the next
/// decorator sees the new members.
consteval decorator_result add_members(token_sequence __ts) {
  return decorator_result{decorator_action::add_members, __ts.__info(), {},
                          {}};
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

/// For a template: the metafunction runs with a reflection of each
/// specialization when it is formed for the first time (named, or produced
/// by substitution), before and without its instantiation (spec 12.3).
consteval decorator_result on_substitution(info __metafn) {
  return decorator_result{decorator_action::on_substitution, {}, __metafn, {}};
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

/// The metafunction __metafn runs next (spec 13.2): at once on the tokens of
/// the declaration if its parameter is a token sequence, otherwise on the
/// parsed entity, like a decorator written after this one.
consteval decorator_result then(info __metafn) {
  return decorator_result{decorator_action::then, {}, __metafn, {}};
}

/// The decorated entity is processed completely; then its name is unbound
/// from its scope.
consteval decorator_result discard() {
  return decorator_result{decorator_action::discard, {}, {}, {}};
}

/// For the function __f, whose own decorators are running and whose body is
/// not parsed yet: __body is its body, parsed where the written one would
/// have been: a compound-statement, a function-try-block, or for a
/// constructor a ctor-initializer and a compound-statement (it replaces the
/// written ctor-initializer). function_body_of(__f) gives it from then on.
consteval void set_body(info __f, token_sequence __body) {
  __builtin_ti_edit(4, __f, __body.__info());
}

/// For the variable or non-static data member __v, whose own decorators are
/// running and whose initializer is not parsed yet: __init is its
/// initializer ('= e', a braced-init-list or, for a variable not declared in
/// a class, '( e )'), parsed where the written one would have been; the empty
/// sequence removes the written one.
consteval void set_initializer(info __v, token_sequence __init) {
  __builtin_ti_edit(5, __v, __init.__info());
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

/// add_base (project extension, -ftoken-injection): bases added to an open
/// class. Evaluated by clang/lib/AST/Meta/MetaTokens.cpp
/// (__builtin_ti_edit).
enum class access_kind { public_, protected_, private_ };

/// The access in effect where the consteval block being evaluated stands in
/// a class body (spec 2.3). Throws outside a class body.
consteval access_kind current_access() {
  long __a = __builtin_ti_token_query(6, 0);
  if (__a < 0)
    __library_error("current_access: the consteval block is not in a class body");
  return static_cast<access_kind>(__a);
}

/// The tokens 'public:', 'protected:' or 'private:'.
// A template, so that in native code std::meta::native::access_specifier
// (found along with this one by argument-dependent lookup on the
// enumeration) is chosen (4.4).
template <class = void>
consteval token_sequence access_specifier(access_kind __k) {
  switch (__k) {
  case access_kind::public_:
    return ^^{ public: };
  case access_kind::protected_:
    return ^^{ protected: };
  default:
    return ^^{ private: };
  }
}

struct base_options {
  access_kind access = access_kind::public_;
  bool is_virtual = false;
};

/// A base description (like data_member_spec, a value attached to no
/// class): the class type __type with the access and virtualness of
/// __options. Equal descriptions compare equal; add_base takes them.
consteval info define_base(info __type, base_options __options = {}) {
  return __builtin_ti_edit(1, __type, static_cast<int>(__options.access),
                           __options.is_virtual ? 1 : 0);
}

/// Appends the direct base __base (a base description, or a class type for
/// a public non-virtual base) to the class __cls, which is being defined.
/// A non-empty __init (starting with ( or {) initializes the base in the
/// user-provided constructors of __cls that do not name it. Allowed where
/// queue_injection is. \return the reflection of the new direct base
/// relationship (an element of bases_of(__cls)).
consteval info add_base(info __cls, info __base, token_sequence __init = {}) {
  return __builtin_ti_edit(2, __cls, __base, __init.__info());
}


} // namespace meta
} // namespace std

#endif // defined(__cpp_impl_token_injection)

#endif // __CLANG_META_DECORATORS_H
