//===--- BuiltinsTokenInjection.td - Token injection builtins ---*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Builtins of the token injection extension (clang/docs/TokenInjection.rst),
// available with -ftoken-injection. The <meta> functions of token injection
// are implemented with them.
//
//===----------------------------------------------------------------------===//

// All token injection builtins are consteval.
class TokenInjectionBuiltin<string name, string prototype,
                            list<Attribute> Attrs = []>
    : LangBuiltin<"TOKEN_INJECTION_LANG"> {
  let Spellings = [!strconcat("__builtin_ti_", name)];
  let Prototype = prototype;
  let Attributes = !listconcat([Consteval], Attrs);
}

//===----------------------------------------------------------------------===//
// Test-only builtins, available with -cc1 -fti-test-hooks. They drive the hook
// layer (Sema-to-Parser parsing, evaluator-requested effects) before the
// features that use it exist. They are constexpr, not consteval, so that tests
// also observe evaluations that are not immediate invocations (static_assert
// conditions, constexpr variable initializers, ...).
//===----------------------------------------------------------------------===//

class TokenInjectionTestBuiltin<string name, string prototype,
                                list<Attribute> Attrs = []>
    : LangBuiltin<"TI_TEST_HOOKS_LANG"> {
  let Spellings = [!strconcat("__builtin_ti_test_", name)];
  let Prototype = prototype;
  let Attributes = !listconcat([NoThrow, Constexpr], Attrs);
}

// int __builtin_ti_test_count(int key): increments the evaluation counter for
// key and returns its new value.
def TITestCount : TokenInjectionTestBuiltin<"count", "int(int)">;

// int __builtin_ti_test_add_member((C *)0, "member-declarations"): parses the
// string as member-declarations of the open class C, now.
def TITestAddMember : TokenInjectionTestBuiltin<"add_member", "int(...)",
                                                [CustomTypeChecking]>;

// int __builtin_ti_test_member_count((C *)0): the number of named members of C
// that are not implicit, now.
def TITestMemberCount : TokenInjectionTestBuiltin<"member_count", "int(...)",
                                                  [CustomTypeChecking]>;
