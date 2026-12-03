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

// Native macro libraries. Both are replaced when they are checked, without
// evaluation.

// int __builtin_ti_test_native_require("name"): finds the native macro
// library name in the -fnative-macro-path= directories and loads it, now;
// replaced by 1.
def TITestNativeRequire : TokenInjectionTestBuiltin<"native_require",
                                                    "int(...)",
                                                    [CustomTypeChecking]>;

// const char *__builtin_ti_test_native_call_text(fn, "argument"): looks fn up
// in the loaded native macro libraries and calls it with the text interface
// (std::meta::native_result fn(const char *)), now; replaced by a string
// literal holding the text it returns.
def TITestNativeCallText : TokenInjectionTestBuiltin<"native_call_text",
                                                     "char const*(...)",
                                                     [CustomTypeChecking]>;

// const char *__builtin_ti_test_native_call_seq(fn, "tokens"): calls the
// structured native function fn (tin_result fn(const tin_api *, tin_seq,
// tin_seq *)) with the tokens of the text, now; replaced by a string literal
// printing the tokens it returns. Declared here so that the native session
// (NAT-SESSION) needs no new builtin; until then it is diagnosed.
def TITestNativeCallSeq : TokenInjectionTestBuiltin<"native_call_seq",
                                                    "char const*(...)",
                                                    [CustomTypeChecking]>;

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
