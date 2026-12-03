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

// The parse builtins are replaced when they are checked, without evaluation:
// they parse the contents of their string literal argument (no escapes; a raw
// string literal for tokens containing quotes) through the parser's token
// injection handler, at the location of the call.

// __builtin_ti_test_parse_stmts("statements"): in a function body; parses
// the statements in a block at the call and is replaced by them (a void
// statement expression).
def TITestParseStmts : TokenInjectionTestBuiltin<"parse_stmts", "int(...)",
                                                 [CustomTypeChecking]>;

// int __builtin_ti_test_parse_members((C *)0, "member-declarations"): parses
// the member-declarations into C; 1 on success, 0 after errors.
def TITestParseMembers : TokenInjectionTestBuiltin<"parse_members",
                                                   "int(...)",
                                                   [CustomTypeChecking]>;

// int __builtin_ti_test_parse_decls("declarations"): parses the declarations
// into the innermost enclosing namespace of the call; 1 on success, 0 after
// errors.
def TITestParseDecls : TokenInjectionTestBuiltin<"parse_decls", "int(...)",
                                                 [CustomTypeChecking]>;

// __builtin_ti_test_parse_expr("expression"): replaced by the expression,
// parsed at the call.
def TITestParseExpr : TokenInjectionTestBuiltin<"parse_expr", "int(...)",
                                                [CustomTypeChecking]>;

// Reserved generic test builtins __builtin_ti_test_generic0 ... 7, so that
// tickets can add test hooks without a clang-wide rebuild. Each is
// int(...) with custom type checking: the ticket that takes one gives it
// its meaning (argument and result types in the Sema check, evaluation in the
// bytecode interpreter) and documents it here. Until then a call is not a
// constant expression.
//
// generic0 (T0-NODES): __builtin_ti_test_generic0(mode, "text", args...)
// builds the token injection AST nodes for dump and serialization tests:
// mode 0 gives a CXXTokenSequenceExpr of the tokens (identifiers __interp are
// interpolation slots for args); mode 1, in a template only, gives
// ({ InjectedTokensStmt }) with the tokens and args as bindings
// (clang/lib/Sema/TokenInjectionNodeTest.cpp).
def TITestGeneric0 : TokenInjectionTestBuiltin<"generic0", "int(...)",
                                               [CustomTypeChecking]>;
// generic1 (INF-LOC): int __builtin_ti_test_generic1(mode, "declarations")
// gives the tokens expansion locations of kind `mode` (SrcMgr::ExpansionKind;
// 16 + kind: relocated twice; -1: lowers the injection location limit) at the
// call and parses them as declarations of the enclosing namespace.
def TITestGeneric1 : TokenInjectionTestBuiltin<"generic1", "int(...)",
                                               [CustomTypeChecking]>;
// generic2 (G6-NESTED): int __builtin_ti_test_generic2(^^e [, fallback]) is
// the value of the initializer of the integer variable e, or of the call e()
// of the function e without parameters, evaluated as an evaluation nested in
// the running one; if that fails and fallback is given, fallback (bytecode
// only; ByteCode/InterpBuiltinMeta.cpp).
def TITestGeneric2 : TokenInjectionTestBuiltin<"generic2", "int(...)",
                                               [CustomTypeChecking]>;
// generic3 (INF-MUT): int __builtin_ti_test_generic3(mode, arg), in the member
// specification of a class that is not a template, edits that class: mode 0
// removes the members named by the string literal arg ("~X": destructor),
// mode 1 adds the class *arg as a base, mode 2 as a virtual base
// (clang/lib/Sema/SemaClassMutation.cpp).
def TITestGeneric3 : TokenInjectionTestBuiltin<"generic3", "int(...)",
                                               [CustomTypeChecking]>;
def TITestGeneric4 : TokenInjectionTestBuiltin<"generic4", "int(...)",
                                               [CustomTypeChecking]>;
def TITestGeneric5 : TokenInjectionTestBuiltin<"generic5", "int(...)",
                                               [CustomTypeChecking]>;
def TITestGeneric6 : TokenInjectionTestBuiltin<"generic6", "int(...)",
                                               [CustomTypeChecking]>;
def TITestGeneric7 : TokenInjectionTestBuiltin<"generic7", "int(...)",
                                               [CustomTypeChecking]>;
