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
// Token sequences (T1). <meta> (clang/lib/Headers/cxx/__meta/tokens.h)
// implements std::meta::token_sequence and std::meta::token as classes around
// one std::meta::info whose reflection is a token sequence
// (ReflectionKind::TokenSequence; a token is a sequence of one token). The
// operation is the first argument, an integer constant; the numbers are an
// interface between <meta> and clang/lib/AST/Meta/MetaTokens.cpp, which
// evaluates them. A sequence argument is an info or a token_sequence/token
// object. Calls are checked by clang/lib/Sema/SemaMetaTokens.cpp.
//===----------------------------------------------------------------------===//

// std::meta::info __builtin_ti_token_seq(op, args...): a new sequence (or,
// for 11 and 12, another reflection).
//    0 (raw, s1, ..., sN)   the tokens of raw with its I-th interpolation
//                           slot replaced by the tokens of sI (what the
//                           compiler builds for a ^^{ } literal)
//    1 ()                   the empty sequence
//    2 (a, b)               a followed by b
//    3 (s, pos, n)          the tokens [pos, pos + n) of s (n clamped)
//    4 (v)                  a value token for the constant v (a string
//                           becomes a string literal token)
//    5 (r)                  an entity token for the reflection r
//    6 (op)                 the token of the std::meta::operators value op
//    7 (p)                  the token of the std::meta::punctuator value p
//    8 (pieces...)          id: one identifier from strings and integers
//    9 (pieces...)          str_lit: one string literal token
//   10 (pieces...)          tokenize: the tokens of the concatenated text,
//                           lexed without preprocessing
//   11 (t)                  entity_of: the reflection of an entity token
//   12 (t)                  constant_of: the value of a value token, as
//                           reflect_constant gives it
//   13                      unused (native_call is __builtin_ti_native)
//   14 (s, kind, msg...)    error_at (kind 0), warning_at (1), note_at (2):
//                           the diagnostic msg (a string as pointer and
//                           length) at the first token of s; the null
//                           reflection
//   15 (T, enc)             wire_token: a value token of the wire type T
//                           whose encoding is enc (std::meta::__wire_encode;
//                           the token is the call __wire_decode<T>(enc))
//   16 (t)                  wire_value: the encoding inside the wire token t
//                           (the argument of its __wire_decode), or the null
//                           reflection if t is not a wire token
def TITokenSeq : TokenInjectionBuiltin<"token_seq", "std::meta::info(...)",
                                       [NoThrow, CustomTypeChecking]>;

// long __builtin_ti_token_query(op, s): a property of a sequence or token.
//    0 size
//    1 token_kind of the first token (std::meta::token_kind)
//    2 the std::meta::operators value of the token, or 0
//    3 the std::meta::punctuator value of the token, or -1
//    4 whether the token is an entity token
//    5 whether the token is a value token
def TITokenQuery : TokenInjectionBuiltin<"token_query", "long int(...)",
                                         [NoThrow, CustomTypeChecking]>;

// const char *__builtin_ti_token_text(op, arg): text in static storage.
//    0 (s)   display_string_of: the tokens, a space where the source had one
//            or where two tokens would join
//    1 (s)   pretty_string_of: several lines, indented
//    2 (t)   the spelling of the identifier token t
//    3 (p)   the spelling of the std::meta::punctuator value p
//    4 (s)   source_text_of: the text of s as written, if s is one piece of
//            source text (TokenSequenceLexing.h, getSourceText), else a null
//            pointer
def TITokenText : TokenInjectionBuiltin<"token_text", "char const*(...)",
                                        [NoThrow, CustomTypeChecking]>;

//===----------------------------------------------------------------------===//
// Injection (T1-INJECT). void __builtin_ti_inject(op, args...): an effect of
// the evaluation of a consteval block (clang/AST/TokenInjectionSema.h), for
// the <meta> functions of clang/lib/Headers/cxx/__meta/inject.h. Evaluated in
// clang/lib/AST/Meta/MetaTokens.cpp, checked in
// clang/lib/Sema/SemaMetaTokens.cpp.
//    0 (s)      queue_injection(s): s is parsed right after the consteval
//               block, as if it followed the block
//    1 (t, s)   queue_injection(t, s): likewise, as declarations of the
//               namespace t (a class t: from a decorator of t only)
//    2 (s)      immediate_injection(s): s is parsed now, during the
//               evaluation, where the consteval block is
//    3 (s, d)   at_runtime(s, d): the statements s run during dynamic
//               initialization (parsed at the end of the translation unit);
//               d: 1 if a sequence equal to an earlier one is queued again
//===----------------------------------------------------------------------===//
def TIInject : TokenInjectionBuiltin<"inject", "void(...)",
                                     [NoThrow, CustomTypeChecking]>;

//===----------------------------------------------------------------------===//
// Raw-token macro calls (T2-CALL, T2-RECV). long __builtin_ti_macro_query(op):
// a property of the macro call whose expansion is being evaluated, for the
// <meta> functions of clang/lib/Headers/cxx/__meta/tokens.h. Evaluated in
// clang/lib/AST/Meta/MetaTokens.cpp (TokenInjectionSema::macroCallQuery),
// checked in clang/lib/Sema/SemaMetaTokens.cpp. Outside the evaluation of a
// macro call it is not a constant expression.
//    0 ()       macro_receiver_is_arrow: 1 if the innermost call is written
//               obj->name!(...), 0 for obj.name!(...) and name!(...)
//===----------------------------------------------------------------------===//
def TIMacroQuery : TokenInjectionBuiltin<"macro_query", "long int(...)",
                                         [NoThrow, CustomTypeChecking]>;

//===----------------------------------------------------------------------===//
// Native metafunctions (NAT-CALL; the GCC fork's X4), for the <meta> functions
// native_call and require_native_library of
// clang/lib/Headers/cxx/__meta/tokens.h. Evaluated in
// clang/lib/AST/Meta/MetaNative.cpp (through TokenInjectionSema), checked in
// clang/lib/Sema/SemaMetaTokens.cpp. They run native code, so only the
// evaluation the language requires runs them (not a speculative one, not the
// check for a potential constant expression). Errors of the program (the
// option is off, no library, a wrong signature) are reported at the call; a
// failure the native function reports is thrown as std::meta::exception
// with from() the native function.
//
// std::meta::info __builtin_ti_native(op, args...):
//    0 (fn, s)    native_call: the tokens the native function fn makes from
//                 s (the text interface gets the source text of s)
//    1 (p, n)     require_native_library(string_view(p, n)): loads the
//                 library now; the null reflection
// long __builtin_ti_native_query(op, fn):
//    0 (fn)       the interface of fn: 0 none (not a function, or neither
//                 signature), 1 text, 2 structured
//===----------------------------------------------------------------------===//
def TINative : TokenInjectionBuiltin<"native", "std::meta::info(...)",
                                     [NoThrow, CustomTypeChecking]>;
def TINativeQuery : TokenInjectionBuiltin<"native_query", "long int(...)",
                                          [NoThrow, CustomTypeChecking]>;

//===----------------------------------------------------------------------===//
// Token reflections (T7-REC, -ftoken-reflections): the tokens of parts of
// declarations as written in this translation unit, for the <meta> functions
// of clang/lib/Headers/cxx/__meta/token-reflections.h (the GCC fork's X1).
// Evaluated in clang/lib/AST/Meta/MetaTokens.cpp, checked in
// clang/lib/Sema/SemaMetaTokens.cpp. Errors are thrown as
// std::meta::exception. b is a function-body reflection
// (ReflectionKind::FunctionBody), d a class-definition reflection
// (ReflectionKind::ClassDefinition).
//
// std::meta::info __builtin_ti_token_reflection(op, args...):
//    0 (r)      default_argument_of: the tokens after the '=' of parameter r
//    1 (r)      default_initializer_of: the default member initializer of
//               the non-static data member r ('= e': e; '{...}' whole)
//    2 (r)      function_body_of: the function-body reflection of function r
//    3 (b)      body_tokens_of: the compound-statement with its braces, or
//               the function-try-block without the ctor-initializer
//    4 (b, i)   member_initializers_of, entry i: what it initializes (the
//               member, base class type or target constructor), or null
//    5 (b, i)   ... entry i: its initializer with its ( ) or { }
//    6 (r)      class_definition_of: the class-definition reflection of the
//               class r
//    7 (d)      member_specification_tokens_of: the tokens between the braces
//    8 (d)      base_clause_tokens_of: the base-clause without the ':'
//    9 (r)      declaration_tokens_of: the declaration of the decorated
//               entity r as written after its decorators (-fdecorators;
//               needs no -ftoken-reflections)
//   10 (r)      initializer_tokens_of: the initializer of the variable, data
//               member or parameter r as written after its declarator ('= e'
//               with the '=', '{...}', '(...)'), or the one set_initializer
//               gave; empty when there is none
def TITokenReflection : TokenInjectionBuiltin<"token_reflection",
                                              "std::meta::info(...)",
                                              [NoThrow, CustomTypeChecking]>;

// long __builtin_ti_token_reflection_query(op, r):
//    0 (r)      is_function_body
//    1 (r)      is_class_definition
//    2 (d)      class_key_of: 0 class, 1 struct, 2 union
//               (std::meta::class_key)
//    3 (b)      member_initializers_of: the number of entries
def TITokenReflectionQuery : TokenInjectionBuiltin<"token_reflection_query",
                                                   "long int(...)",
                                                   [NoThrow,
                                                    CustomTypeChecking]>;

//===----------------------------------------------------------------------===//
// Edits of entities (T4-ADD). std::meta::info __builtin_ti_edit(op, args...),
// for the <meta> functions of clang/lib/Headers/cxx/__meta/annotations.h.
// Evaluated in clang/lib/AST/Meta/MetaTokens.cpp (TokenInjectionSema), checked
// in clang/lib/Sema/SemaMetaTokens.cpp. Allowed where queue_injection is (a
// consteval block, a decorator, a metafunction a decorator result runs), never
// in a speculative evaluation. The edit takes effect at the call, so the rest
// of the evaluation sees it; it is undone if the evaluation fails.
//    0 (e, v, d)  annotate(e, v, d): adds the annotation whose underlying
//                 constant v reflects (reflect_constant) to the entity e, as
//                 if [[=v]] had been written on its latest declaration; if d
//                 is 0, nothing when an equal annotation is already there.
//                 Returns the null reflection.
//    1 (t, a, v)  define_base(t, {a, v}): the base description
//                 (ReflectionKind::BaseDescription) of the class type t with
//                 access a (0 public, 1 protected, 2 private), virtual if v is
//                 not 0. A value: allowed in any constant evaluation.
//    2 (c, b, s)  add_base(c, b, s): appends the base b (a base description,
//                 or a class type for a public non-virtual base) to the class
//                 c, which is being defined, with the default initializer s (a
//                 token sequence, empty for none) that user-provided
//                 constructors not naming the base use. Returns the
//                 BaseSpecifier reflection of the new base.
//    3 (r)        remove(r): r is an annotation; it is no annotation of its
//                 entity any more (the others keep their identity). Returns
//                 the null reflection.
//    4 (f, s)     set_body(f, s): the function f, whose own decorators are
//                 running and whose body is not parsed, gets the body s
//                 (beginning with '{', 'try' or ':'), parsed in place of the
//                 written one (SemaDecorator::setBody). Returns the null
//                 reflection.
//    5 (v, s)     set_initializer(v, s): the variable or non-static data
//                 member v, whose own decorators are running and whose
//                 initializer is not parsed, gets the initializer s (empty:
//                 none; else beginning with '=', '{' or, outside a class,
//                 '('), parsed in place of the written one
//                 (SemaDecorator::setInitializer). Returns the null
//                 reflection.
//===----------------------------------------------------------------------===//
def TIEdit : TokenInjectionBuiltin<"edit", "std::meta::info(...)",
                                   [NoThrow, CustomTypeChecking]>;

//===----------------------------------------------------------------------===//
// Queries about edits of entities (T4-SELF). long __builtin_ti_edit_query(op,
// args...), allowed in any constant evaluation; the answer depends on how far
// the translation unit is parsed.
//    0 (r)        is_open(r): 1 if the entity r reflects may still be changed
//                 by its own decorators (SemaDecorator::isOpen), else 0.
//===----------------------------------------------------------------------===//
def TIEditQuery : TokenInjectionBuiltin<"edit_query", "long int(...)",
                                        [NoThrow, CustomTypeChecking]>;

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
// generic4 (INJ-PARSE): __builtin_ti_test_generic4(position, target,
// "tokens") parses the tokens at the InjectedPosition position, at the call
// (TokenInjectionHandler.h; SemaTokenInjectionTest.cpp). target: (C *)0 for
// MemberSpecification; a function, &C::f or (C *)0 (the first undefined
// constructor of C) for FunctionBody; a variable for Initializer; (T *)0 for
// MemInitializer and ExpressionList, which are replaced by T(...) or T{...}
// built from what they produce; ignored otherwise. Positions with an owner
// give 1 on success, 0 after errors; StatementSeq and Expression as
// parse_stmts and parse_expr.
def TITestGeneric4 : TokenInjectionTestBuiltin<"generic4", "int(...)",
                                               [CustomTypeChecking]>;
def TITestGeneric5 : TokenInjectionTestBuiltin<"generic5", "int(...)",
                                               [CustomTypeChecking]>;
def TITestGeneric6 : TokenInjectionTestBuiltin<"generic6", "int(...)",
                                               [CustomTypeChecking]>;
def TITestGeneric7 : TokenInjectionTestBuiltin<"generic7", "int(...)",
                                               [CustomTypeChecking]>;
