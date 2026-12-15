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
//   13 (t)                  gtl::literal_value: the value of the literal
//                           token t (integer, floating, character, true,
//                           false; or a value token), as reflect_constant
//                           gives it
//   15 ()                   current_input (spec 2.9): the place after the
//                           consteval block or macro call being evaluated
//   16 (p)                  token_at: the token at the place p (a sequence
//                           of one token, empty at the end)
//   17 (p)                  next_input: the place after the token at p
//   18 (p)                  skip_group: at an opening bracket, the place
//                           after its closing one
//   19 (p, q)               tokens_between: the tokens of [p, q)
//   14 (s, kind, msg...)    error_at (kind 0), warning_at (1), note_at (2):
//                           the diagnostic msg (a string as pointer and
//                           length) at the first token of s; the null
//                           reflection
def TITokenSeq : TokenInjectionBuiltin<"token_seq", "std::meta::info(...)",
                                       [NoThrow, CustomTypeChecking]>;

// long __builtin_ti_token_query(op, s): a property of a sequence or token.
//    0 size
//    1 token_kind of the first token (std::meta::token_kind)
//    2 the std::meta::operators value of the token, or 0
//    3 the std::meta::punctuator value of the token, or -1
//    4 whether the token is an entity token
//    5 whether the token is a value token
//    6 (0) the access in effect where the consteval block being evaluated
//          stands, as std::meta::access_kind; -1 outside a class body
//    7 the length of the value of the ordinary or UTF-8 string literal
//      token, or -1
//    8 whether the token is joint: the next token of its sequence follows it
//      directly (std::meta::is_joint)
//    9 (s) is_well_formed: 1 if s, queued now with queue_injection, would
//      leave the program well-formed up to its last token (behavior.md
//      2.7); only where queue_injection may be called
//   10 (s ignored) try_queue_injection (2.8): opens a session; 11 (s): checks
//      s as 9 does, after the items accepted in the session, and queues it if
//      it is well-formed: 1 if so; 12 (s ignored): ends the session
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
//    5 (t)   gtl::spelling_of: the spelling of the token t as written (an
//            entity or value token as op 0 prints it)
//    6 (t)   the value of the ordinary or UTF-8 string literal token t
//            (length: query 7), else a null pointer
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
//    2          unused (immediate_injection is not part of the design)
//    3 (s, d)   at_runtime(s, d): the statements s run during dynamic
//               initialization (parsed at the end of the translation unit);
//               d: 1 if a sequence equal to an earlier one is queued again
//    4 (r, f)   queue_meta_function(r, f): f(r) is applied when the block
//               ends, r counting as complete (recon/spec/behavior.md 15.3)
//    5 (p)      queue_resume_at(p): the tokens from current_input() to the
//               place p are removed when the queued tokens are put in
//               (spec 2.9)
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
//   11 (r, f)   the macro declaration(s) std::meta::macro makes for the
//               implementation r (spec 3.2): f 0 both forms, 1 the receiver
//               form, 2 the plain form; 'export' if r is exported, the
//               template-head of a function template as written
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
// Native compile-time code (recon/spec/behavior.md 4.3), for
// clang/lib/Headers/cxx/__meta/native.h. char const *__builtin_ti_native(op,
// args...), evaluated in clang/lib/AST/Meta/MetaNative.cpp (Sema:
// TokenInjectionSema::nativeDecorate / nativeCall, SemaNative.cpp):
//    0 (f, p, n)  native_consteval_as(f, name): checks the function or
//                 function template f and records the name p[0, n) (empty:
//                 its own) it is known under. Returns the name recorded:
//                 empty for f's own qualified name, which is the same as no
//                 name.
//    1 (f, p, n)  native_consteval_implementation_as(f, name): the same for
//                 the native side.
//    2 (p, n)     the call of the native function known under the name of
//                 the function that called the <meta> function: p[0, n) is
//                 the serialized list of the arguments; returns the
//                 serialized result after its 8-byte length (a static
//                 string).
//    3 (f)        "" if the declaration f is exported from its module, else
//                 null.
//    4 (c, p, n)  wire_as(c, name): records the name p[0, n) the class c is
//                 known under in native code (empty: its own).
//    5 (f, p, n, i) the text of a function template forwarding to the
//                 function template f under the name p[0, n): inline (i)
//                 or consteval.
//    6 (c, p, n)  the text of an alias template p[0, n) with the template
//                 parameters of the class template c, naming c.
//    9 (r)        std::meta::native (4.4): a handle for the reflection r
//                 in the next native call (its arguments): 8 bytes,
//                 little-endian.
//   10 (r, p, n)  why std::meta::lookup(r, p[0, n)) fails (4.4); null if
//                 it does not.
//   11 (p, n)     depends_on(p[0, n)): the file goes to the dependency
//                 output; a relative path is relative to the directory of
//                 the file of the call.
//   12 (p, n, l, c, mp, mn) error_in_file(p[0, n), l, c, mp[0, mn)).
//   13 (r, mp, mn) error_at(r, mp[0, mn)): an error at the declaration r.
//===----------------------------------------------------------------------===//
def TINative : TokenInjectionBuiltin<"native", "char const*(...)",
                                     [NoThrow, CustomTypeChecking]>;

// std::meta::info __builtin_ti_native_type(op, args...), evaluated in
// MetaNative.cpp (Sema: SemaNative::typeNamed):
//    0 (p, n)  the type of the program known in native code under the name
//              p[0, n) (std::meta::__builtin_ti_native_ref 3 spells it so):
//              the type an exception that crossed is thrown as (4.3). The
//              null reflection if there is none.
//    1 (h)     the reflection the handle h of a running native call, or of
//              the one that ended last, stands for (4.4).
//    2 ()      where the std::meta::native::exception that left the last
//              native call points (the null reflection if nowhere).
//    3 (r, p, n) std::meta::lookup(r, p[0, n)) (4.4); the null
//              reflection if nothing is found or the lookup fails.
def TINativeType : TokenInjectionBuiltin<"native_type", "std::meta::info(...)",
                                         [NoThrow, CustomTypeChecking]>;

//===----------------------------------------------------------------------===//
// Modules (recon/spec/behavior.md 5.2-5.4), for the <meta> functions of
// clang/lib/Headers/cxx/__meta/modules.h. Evaluated in
// clang/lib/AST/Meta/MetaModules.cpp.
// std::meta::info __builtin_ti_module(op, args...):
//    0 ()       current_module(): the module of this translation unit (null
//               outside a module unit)
//    1 (s)      the module whose name is the tokens s (a.b, a.b:p), which
//               this translation unit imports (reflect_module!); an error
//               otherwise
//    2 (r)      add_module_export(r): an effect; null reflection
// long __builtin_ti_module_query(op, args...):
//    0 (r)      is_exported(r)
//    1 ()       is_native_module(): whether this is the native build (4.5)
//===----------------------------------------------------------------------===//
def TIModule : TokenInjectionBuiltin<"module", "std::meta::info(...)",
                                     [NoThrow, CustomTypeChecking]>;
def TIModuleQuery : TokenInjectionBuiltin<"module_query", "long int(...)",
                                          [NoThrow, CustomTypeChecking]>;

// Preprocessor macros from code (recon/spec/behavior.md 3.9), for the <meta>
// functions of clang/lib/Headers/cxx/__meta/preprocessor.h. Evaluated in
// clang/lib/AST/Meta/MetaPreprocessor.cpp.
// std::meta::info __builtin_ti_preprocessor(op, args...):
//    0 ()                current_preprocessor_context()
//    1 (c)               macro_definitions_of(c)
//    2 (c)               translation_unit_of(c)
//    3 (c)               evaluation_place_of(c)
//    4 (d, tu, pl, s)    preprocess(d, tu, pl, s): a token sequence
// long __builtin_ti_preprocessor_query(op, args...):
//    0 (d)               the number of macros of d
//    1 (d, s, n)         the macro named by the string s of length n: -1
//                        none, 0 object-like, 1 function-like
// const char *__builtin_ti_preprocessor_text(op, args...):
//    0 (d, i)            the name of the i-th macro of d
//    1 (d, i)            its replacement list
def TIPreprocessor : TokenInjectionBuiltin<"preprocessor", "std::meta::info(...)",
                                           [NoThrow, CustomTypeChecking]>;
def TIPreprocessorQuery : TokenInjectionBuiltin<"preprocessor_query",
                                                "long int(...)",
                                                [NoThrow, CustomTypeChecking]>;
def TIPreprocessorText : TokenInjectionBuiltin<"preprocessor_text",
                                               "char const*(...)",
                                               [NoThrow, CustomTypeChecking]>;

// void __builtin_ti_native_ref(op, args...): replaced when it is checked
// (SemaNative.cpp), never evaluated:
//    0 ()         in the body of a function decorated with
//                 native_consteval_as: the call
//                 ::std::meta::__native_call<R>(parameters...) for the
//                 function's return type R.
//    1 ("name", (R (*)(P...))0)  in the translation unit generated for
//                 native code: the native function known under "name" with
//                 exactly that type.
//    2 ("name", (R (*)(P...))0, targs...)  the same for the specialization
//                 of a native function template for the template arguments
//                 targs, all of them: a type T as __tin_type<T>{} (declared
//                 in the unit's prelude), a value as itself.
//    3 ((T *)nullptr)  the name T is known under (4.2), a string literal.
//    4 ((T *)nullptr)  std::meta::__native_types<U...>{}: the types U of the
//                 complete specializations of std::meta::wire where it is
//                 instantiated (T only delays it to the instantiation).
//    5 ()         takes the snapshot of the crossing types that op 4 with a
//                 third argument 1 or 2 compares with: an int 0.
//    6 ((T *)nullptr)  whether the class T has the shape the standard
//                 structural rule asks of the class itself: literal, its
//                 bases public and not virtual, its non-static data members
//                 public, not mutable, of no rvalue reference type (their
//                 types are not looked at): a bool (native_query.h).
def TINativeRef : LangBuiltin<"TOKEN_INJECTION_LANG"> {
  let Spellings = ["__builtin_ti_native_ref"];
  let Prototype = "void(...)";
  let Attributes = [NoThrow, CustomTypeChecking];
}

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
