//==--- DiagnosticTokenInjectionKinds.td - token injection diagnostics ----===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Diagnostics of the token injection extension, emitted from any library
// (Frontend, Lex, Parse, Sema, AST, Serialization). Include
// "clang/Basic/DiagnosticTokenInjection.h" to use them.
//
//===----------------------------------------------------------------------===//

// Warning groups of the component.
def TokenInjectionLocations : DiagGroup<"token-injection-locations">;
// std::meta::warning_at, as the GCC implementation.
def MetaDiagnostics : DiagGroup<"meta-diagnostics">;

let Component = "TokenInjection" in {
let CategoryName = "Token Injection Issue" in {

// Options.
def err_ti_option_requires_cxx26 : Error<
  "'%0' requires '-std=c++26' or later">;
def err_ti_option_not_in_objc : Error<
  "'%0' is not supported in Objective-C or Objective-C++">;

// Parsing injected tokens.
def err_ti_no_parser : Error<
  "cannot parse injected tokens here: no parser is available">;
def err_ti_inject_into_enclosing_class : Error<
  "cannot inject members into %0 while the definition of the nested class %1 "
  "is being parsed">;
def err_ti_tokens_after_injected_expression : Error<
  "extra tokens after the injected expression">;
def err_ti_unexpected_injected_token : Error<
  "unexpected token in injected tokens">;

// Injection (T1-INJECT; texts of the GCC implementation).
def note_ti_inject_outside_block : Note<
  "'%0' not evaluated from 'consteval' block">;
def note_ti_inject_bad_target : Note<
  "first argument of 'queue_injection' does not represent a namespace or a "
  "class">;
// Edits of entities (T4-ADD; __builtin_ti_edit).
def note_ti_set_body_not_function : Note<"'set_body' applies to a function">;
def note_ti_set_body_here : Note<"body given by 'set_body' here">;
def note_ti_set_body_bad_start : Note<
  "the body given to 'set_body' must begin with '{', 'try' or, for a "
  "constructor, ':'">;
def note_ti_set_initializer_bad_entity : Note<
  "'set_initializer' applies to a variable, a non-static data member or a "
  "function parameter">;
def note_ti_set_initializer_bad_start : Note<
  "the %select{initializer|initializer|default argument}0 given to "
  "'set_initializer' must begin with '='%select{, '(' or '{'| or '{'|}0">;
def note_ti_set_initializer_not_inline : Note<
  "%0 is not open: it is declared in its class without 'inline', so an "
  "initializer belongs to its definition outside the class (decorate that "
  "one)">;
def note_ti_set_initializer_spec_param : Note<
  "'set_initializer' on a parameter of the specialization %0 is not "
  "supported (its default arguments are those of its template)">;
def note_ti_self_edit_not_own : Note<
  "'%0' can change only the declaration being decorated, while its "
  "decorators run">;
def note_ti_remove_bad_reflection : Note<
  "'remove' needs a reflection of an annotation">;
def note_ti_annotate_bad_entity : Note<
  "first argument of 'annotate' does not represent a class, enumeration, "
  "variable, function, namespace, enumerator or non-static data member">;
def note_ti_annotate_bad_value : Note<
  "second argument of 'annotate' does not represent a value">;
// define_base / add_base (texts of the GCC implementation).
def note_ti_define_base_not_type : Note<
  "first argument of 'define_base' does not represent a type">;
def note_ti_define_base_bad_access : Note<
  "invalid access in 'base_options'">;
def note_ti_base_not_class : Note<
  "base type %0 fails to be a struct or class type">;
def note_ti_add_base_not_class : Note<
  "first argument of 'add_base' does not represent a class">;
def note_ti_add_base_not_open : Note<
  "cannot add a base to %0: class is %select{already complete|"
  "not being defined}1">;
def note_ti_add_base_union : Note<"cannot add a base to the union %0">;
def note_ti_add_base_bad_base : Note<
  "second argument of 'add_base' is neither a type nor a base description">;
def note_ti_add_base_self : Note<"class %0 cannot be a base of itself">;
def note_ti_add_base_incomplete : Note<"invalid use of incomplete type %0">;
def note_ti_add_base_anonymous : Note<
  "base type %0 is anonymous struct type">;
def note_ti_add_base_final : Note<
  "cannot derive from 'final' base %0 in derived type %1">;
def note_ti_add_base_duplicate : Note<"duplicate base type %0 invalid">;
def note_ti_add_base_bad_init : Note<
  "the initializer of a base added by 'add_base' must start with '(' or "
  "'{'">;
def err_ti_added_base_init_unused : Error<
  "%select{implicit default constructor|defaulted default constructor|"
  "constructor}0 of %1 %select{||inherited from %3 }0does not use the "
  "initializer of the base %2 added by 'add_base'">;
def note_ti_added_base_init_fix : Note<
  "only user-provided constructors use it%select{; declare a user-provided "
  "default constructor, or a deleted one|}0">;
def err_ti_inject_into_class : Error<
  "'queue_injection' into the class %0 is allowed only from a decorator of "
  "that class">;
def err_ti_inject_into_complete_class : Error<
  "%0 is complete; only its own decorators can still add to it">;
def err_ti_injection_closes_definition : Error<
  "injected tokens close the %select{class|function|namespace}0 definition "
  "in which they are injected">;
def err_ti_injection_unexpected_close_brace : Error<
  "unexpected '}' in injected token sequence">;
// Tokens produced by metaprogramming cannot change the module structure of the
// translation unit (T1-MODDECL; GCC cp_reject_module_tokens).
def err_ti_injected_module_decl : Error<
  "%select{a module-declaration|an import-declaration}0 cannot come from "
  "injected tokens%select{|; write the import in the source file}0">;
// One level of the expansion chain of a diagnostic in injected tokens (the
// kind is SrcMgr::ExpansionKind minus one).
def note_ti_expansion : Note<
  "%select{in expansion of macro '%1'|in token sequence injected here|"
  "in code queued by at_runtime here|in body set here by set_body|"
  "in initializer set here by set_initializer}0">;

// Source locations of injected tokens.
def warn_ti_injection_locations_exhausted : Warning<
  "too many injected tokens; injected code is no longer traced in "
  "diagnostics">, InGroup<TokenInjectionLocations>;

// Test-only hooks (-fti-test-hooks).
def err_ti_test_hook_failed : Error<"token injection test hook: %0">;
def note_ti_test_hook : Note<"token injection test hook: %0">;

// Token sequence literals and interpolation (T1; texts of the GCC
// implementation where its tests check them).
def err_ti_literal_unclosed : Error<
  "token sequence literal is missing its closing '}'">;
def err_ti_literal_requires_meta : Error<
  "a token sequence literal requires '%0'; include <meta>">;
// A preprocessing token that is no token of C++ where the tokens of a sequence
// are lexed (TokenSequenceLexing.h).
def err_ti_stray_token : Error<
  "%select{stray '%1' in program|missing terminating %1 character}0">;
// std::meta::error_at, warning_at and note_at: the text the program gives.
def err_ti_meta_diag_at : Error<"%0">;
def warn_ti_meta_diag_at : Warning<"%0">, InGroup<MetaDiagnostics>;
def note_ti_meta_diag_at : Note<"%0">;
def err_ti_interp_outside_literal : Error<
  "interpolation outside a token sequence literal">;
def err_ti_bad_interpolator : Error<
  "expected '(', 'tokens(', 'id(' or '$' after '\\' in a token sequence "
  "literal">;
def err_ti_dollar_expected_identifier : Error<
  "expected an identifier after '$'">;
def err_ti_interp_level : Error<
  "this interpolator belongs to the literal %0 %plural{1:level|:levels}0 "
  "outward, but only %1 %plural{1:literal encloses|:literals enclose}1 the "
  "one it is in">;
def note_ti_interp_level : Note<
  "each '^' after the backslash goes one literal outward">;
def note_ti_interp_level_lookup : Note<
  "if a name is not found, the tokens may have been put into a further token "
  "sequence literal">;
def err_ti_interp_separator_without_pack : Error<
  "a separator after ';' needs a pack expansion '...' before it">;
def err_ti_interp_extra_separator : Error<
  "an interpolation has at most one separator">;
def err_ti_interp_id_args : Error<
  "'\\id' needs at least one argument, a string first">;
// An operand that std::meta::__interpolable rejects (GCC 70a151375c7).
def err_ti_interp_not_interpolable : Error<
  "'\\( )' takes a token sequence, a token or a reflection, not a value of "
  "type %0">;
def note_ti_interp_reflect_constant : Note<
  "a value is inserted as '\\(std::meta::reflect_constant(v))'">;

// Token sequence builtins (notes of a failed constant evaluation).
def note_ti_cannot_become_token : Note<"%0 cannot become a token">;
def note_ti_invalid_identifier : Note<"'%0' is not a valid identifier">;
def note_ti_first_piece_not_string : Note<
  "the first argument must be a string">;
def note_ti_bad_piece : Note<"arguments must be strings or integers">;
def note_ti_bad_string_kind : Note<
  "only ordinary and UTF-8 strings can become tokens">;
def note_ti_tokenize_failed : Note<
  "cannot tokenize '%0': %select{stray '%2' in program|"
  "missing terminating %2 character}1">;
def note_ti_expected_token_sequence : Note<
  "expected a token sequence%select{|, but got %1}0">;
def note_ti_expected_one_token : Note<
  "expected exactly one token, but got %0">;
def note_ti_bad_token_operation : Note<
  "%0: %1 is not a valid operation">;
def note_ti_not_entity_token : Note<
  "the token is not %select{an entity|a value}0 token">;
def err_ti_bad_token_builtin_call : Error<
  "%0: %1">;

// Token reflections (T7-REC; the what() texts of the GCC implementation).
def note_ti_tokrefl_not_kind : Note<
  "reflection does not represent a %select{function parameter|non-static data "
  "member|function|class|class definition|function body|declaration whose "
  "tokens are recorded (a decorated declaration)|variable, non-static data "
  "member or function parameter}0">;
def note_ti_tokrefl_not_written : Note<
  "%select{parameter has no default argument|member has no default member "
  "initializer|function has no body|class has no definition}0 written in this "
  "translation unit">;
def note_ti_tokrefl_body_not_parsed : Note<
  "the body of '%0' is not parsed at this point; member function bodies are "
  "parsed at the end of the class">;
def note_ti_tokrefl_delegation_target : Note<
  "the target of a delegating constructor of a class template is known only "
  "at instantiation">;
def err_ti_splice_token_reflection : Error<
  "cannot splice a reflection of a %select{function body|class definition}0">;

// Native macro libraries (the texts of the GCC implementation).
def err_native_library_load : Error<
  "cannot load native macro library: %0">;
// %2: a library name (%1 = its file name) or a path (REF-I12).
def err_native_library_not_found : Error<
  "native macro library '%0'%select{ ('%1')|}2 not found">;
def note_native_library_searched : Note<"searched: %0">;
def note_native_library_no_dirs : Note<
  "no directory was searched; use '-fnative-macro-path='">;
def err_native_library_bad_name : Error<
  "'std::meta::require_native_library': '%0' is not a library name or path (a "
  "name like 'mymacros', which is looked up as '%1', or a path containing "
  "'/')">;
def err_native_no_library : Error<
  "%0: no native macro library is loaded; use '-fnative-macro-lib=' or "
  "'std::meta::require_native_library'">;
def err_native_symbol_not_found : Error<
  "%0: %1 (symbol '%2') is not defined in %select{the native macro libraries "
  "required by 'std::meta::require_native_library' or imported modules|"
  "a library given with '-fnative-macro-lib=' (%4)|"
  "the library built from '-fnative-source=' (%5)|"
  "the library built from '-fnative-source=' (%5) or a library given with "
  "'-fnative-macro-lib=' (%4)}3">;
def err_native_library_module_not_found : Error<
  "module '%0' requires the native macro library '%1'%select{ ('%2')|}3, which "
  "was not found">;
def note_native_library_required_by : Note<
  "the library is required by module '%0'">;
// Native code built from source (NAT-SOURCE; the texts of the GCC
// implementation).
def err_native_source_no_driver : Error<
  "cannot build the files of '-fnative-source=': the compiler's own "
  "executable is not known">;
def err_native_source_read : Error<
  "cannot read the native source '%0': %1">;
def err_native_source_run : Error<
  "cannot run '%0' to %select{compile the native source '%2'|link the native "
  "library}1: %3">;
def err_native_source_compile : Error<
  "the native source '%0' does not compile">;
def err_native_source_link : Error<
  "the native library of '-fnative-source=' does not link">;
def note_native_source_output : Note<
  "the native %select{compiler|linker}0 said: %1">;
def err_native_source_store : Error<
  "cannot store %select{the object of the native source '%1'|the native "
  "library}0 in '%2': %3">;
def err_native_source_locked : Error<
  "the native source '%0' is locked by another compiler">;
def remark_native_source : Remark<
  "native %select{source|library}0 '%1': %select{found in the cache|"
  "compiling: %3|linking|built by another compiler}2">,
  InGroup<DiagGroup<"native-source">>, DefaultRemark, ShowInSystemHeader;
// std::meta::native_call (NAT-CALL; the texts of the GCC implementation).
def err_native_call_disabled : Error<
  "'std::meta::native_call' is only available with '-fnative-call' or "
  "'-fnative-macro-lib='">;
def err_native_call_not_function : Error<
  "'native_call': '%0' is not a function">;
def err_native_call_signature : Error<
  "'native_call': '%0' does not have the signature "
  "'std::meta::native_result(const char*)' or "
  "'tin_result(const tin_api*, tin_seq, tin_seq*)'">;
def err_native_call_invalid_handle : Error<
  "'native_call': %0 used an invalid handle: %1">;
def err_native_call_bad_result : Error<
  "'native_call': %0 returned %1, which is not a valid token sequence handle">;

// Raw-token macro calls name!(...) (T2-CALL; the texts of the GCC
// implementation).
def err_ti_macro_not_a_macro : Error<"%0 is not a macro">;
def err_ti_macro_after_template : Error<
  "macro %0 was not declared at the point of definition of the template">;
def note_ti_macro_after_template : Note<"declared here, after the template">;
def err_ti_macro_not_consteval : Error<
  "%0 is not a macro: it is not 'consteval'">;
def err_ti_macro_bad_result : Error<
  "macro %0 does not return a 'std::meta::token_sequence'">;
def err_ti_macro_not_constant : Error<
  "expansion of macro %0 is not a constant expression">;
def err_ti_macro_unterminated : Error<"unterminated macro argument">;
def err_ti_macro_mismatched_bracket : Error<
  "mismatched '%0' in macro argument">;
def err_ti_expansion_depth : Error<
  "macro expansions and injections nested more than %0 deep (use "
  "'-fexpansion-depth=' to increase the maximum)">;
def err_ti_paren_block_dependent : Error<
  "'(consteval { })' in a template at this position is not implemented yet">;
def err_ti_bracket_rule : Error<
  "this '%0' pairs with a '%1' %select{written in the source|introduced by a "
  "consteval block or a macro}2; a bracket introduced by a consteval block or a "
  "macro may only pair with another introduced bracket">;
def note_ti_bracket_rule_open : Note<"the '%0' is here">;
def err_ti_macro_depth : Error<
  "macro expansions nested more than %0 deep in the expansion of %1">;
def note_ti_macro_query_outside_call : Note<
  "'%0' not evaluated in the expansion of a macro call">;
def err_ti_macro_receiver_unavailable : Error<
  "the tokens of the receiver of macro %0 are not available here">;
// Macros are not members; a class has friend macros (T2-FRIENDMAC, GCC
// round 3).
def err_ti_macro_member_function : Error<
  "%0 is a member function: macros are declared at namespace scope">;
def note_ti_macro_member_function : Note<
  "a class associates a macro with itself by a friend declaration: define "
  "the macro before the class and declare it 'friend' in the class">;
def err_ti_macro_no_friend_macro : Error<
  "%0 has no friend macro named %1">;
def err_ti_macro_friend_both : Error<
  "%0 has both a raw-token macro and expression macros named %1 as friends">;

// Expression and operator macros (T2-OPER; the texts of the GCC
// implementation where it has them). %select{expression|operator}0.
def err_ti_macro_decl_expected_impl : Error<
  "expected '= implementation' after the parameters of "
  "%select{expression|operator}0 macro %1">;
def err_ti_macro_decl_empty_impl : Error<
  "expected the implementation function of %select{expression|operator}0 "
  "macro %1">;
def err_ti_macro_decl_after_impl : Error<
  "expected ';' after the implementation function of "
  "%select{expression|operator}0 macro %1">;
def err_ti_macro_decl_bad_impl : Error<
  "the implementation of %select{expression|operator}0 macro %1 is not a "
  "'consteval' function callable as a macro (std::meta::token_sequence "
  "receiver, std::meta::token_sequence args)">;
def err_ti_macro_decl_in_block : Error<
  "an %select{expression|operator}0 macro is declared at namespace or class "
  "scope">;
def err_ti_macro_decl_lexical : Error<
  "expression and operator macros are not available with "
  "'-fmacro-lookup=lexical'">;
def err_ti_macro_expr_use : Error<
  "%0 is an %select{expression macro: write '%1!(...)'|operator macro: it is "
  "used by its operator}2">;
def err_ti_macro_expr_selects_function : Error<
  "'%0!' selects %1, which is not an expression macro">;
def err_ti_macro_expr_other_form : Error<
  "%select{'%0!' declares only macros called with a receiver: write "
  "'obj.%0!(...)'|'%0!' declares only macros called without a receiver: "
  "write '%0!(...)'}1">;
def err_ti_macro_expr_no_match : Error<
  "no expression macro %0 matches the arguments">;
def err_ti_macro_expr_ambiguous : Error<
  "call of expression macro %0 is ambiguous">;
def err_ti_macro_expr_bad_arguments : Error<
  "the arguments of expression macro %0 are not expressions">;
def err_ti_macro_expr_dependent : Error<
  "the call of %select{expression|raw-token}1 macro %0 depends on a template "
  "parameter; such calls are not implemented yet">;
def err_ti_macro_reflect_ambiguous : Error<
  "%0 has more than one declaration; its reflection is ambiguous">;
// Token sequence variables name! (T2-BRACKETLESS).
def err_ti_seq_var_dependent : Error<
  "'%0!': the value of %1 depends on a template parameter; expanding a token "
  "sequence variable at instantiation is not implemented">;

// The hiding marker auto new v = f(v); (T2-HIDE; the text of the GCC
// implementation).
def err_ti_hiding_marker_misplaced : Error<
  "new can only mark a variable declared in a block scope of a function "
  "body">;

// Decorators @d declaration (T4-DEC; the texts of the GCC implementation).
def err_ti_decorator_expected_name : Error<
  "expected a name or '(' after '@'; a decorator that is another expression "
  "is written in parentheses, '@(...)'">;
def err_ti_decorator_grammar : Error<
  "a decorator is a name, possibly qualified and with template arguments, "
  "and at most one call of it or one braced-init-list after it; write any "
  "other expression in parentheses: '@(...)'">;
def err_ti_decorator_scope_continues : Error<
  "after '@', '::' continues the qualified name of the decorator, which then "
  "does not name anything">;
def note_ti_decorator_parenthesize : Note<
  "a declaration that begins with '::' follows a parenthesized decorator: "
  "'@(...) ::...'">;
def err_ti_attributes_before_decorators : Error<
  "attributes before decorators are not supported here; write them after "
  "the decorators">;
def err_ti_decorator_no_declaration : Error<
  "a decorator must be followed by a declaration">;
def err_ti_decorator_no_entity : Error<
  "%select{a using-declaration cannot be decorated: it introduces a name, it "
  "does not declare an entity|a using-directive cannot be decorated|"
  "a using-enum-declaration cannot be decorated: it introduces names, it does "
  "not declare an entity|an explicit instantiation cannot be decorated; the "
  "decorators of a template apply to its specializations|"
  "a static_assert-declaration cannot be decorated}0">;
def err_ti_decorator_unsupported : Error<
  "decorators %0 are not implemented yet">;
def err_ti_decorated_partial_specialization : Error<
  "decorators on a partial specialization are not supported yet">;
def err_ti_partial_specialization_of_decorated : Error<
  "partial specializations of a decorated template are not supported yet">;
def note_ti_template_decorated : Note<"%0 is decorated">;
def err_ti_on_instantiation_misplaced : Error<
  "'on_instantiation' applies to a class template%select{|, not to a "
  "specialization}0">;
def err_ti_decorated_multiple_declarators : Error<
  "a decorated declaration must declare a single entity; split it into "
  "separate declarations">;
def err_ti_decorator_result_undeclared : Error<
  "'std::meta::decorator_result' has not been declared; include <meta>">;
def err_ti_decorator_bad_return : Error<
  "a decorator must return 'std::meta::decorator_result', not %0; use "
  "'keep()' or 'on_finalize(...)'">;
def err_ti_metafunction_bad_return : Error<
  "a metafunction run by a decorator result must return 'void' or "
  "'std::meta::decorator_result', not %0">;
def err_ti_decorator_not_constant : Error<
  "the call of the decorator is not a constant expression">;
def err_ti_decorator_result_malformed : Error<
  "malformed 'std::meta::decorator_result'">;
def err_ti_decorator_result_too_long : Error<
  "'std::meta::decorator_result' chain too long">;
def err_ti_define_outside_not_namespace : Error<
  "'define_outside': not a namespace">;
def err_ti_add_members_not_class : Error<
  "'add_members' applies to the definition of a class">;
def err_ti_decorator_injection_depth : Error<
  "declarations generated by decorators nested more than %0 deep (use "
  "'-fexpansion-depth=' to increase the maximum)">;
def err_ti_add_members_complete : Error<
  "class %0 is already complete: 'add_members' after its work queue">;
def err_ti_decorator_action_unsupported : Error<
  "'%0' in a decorator result is not implemented yet">;
def err_ti_replace_combined : Error<
  "'replace' cannot be combined with '%0' in one result">;
def err_ti_replace_redeclaration : Error<
  "cannot replace %0: it was declared before this declaration">;
def note_ti_replace_earlier : Note<"earlier declaration of %0">;
def err_ti_replace_recursion : Error<
  "'replace' replaced %0 more than %1 times in a row">;
def err_ti_replace_kind : Error<
  "the tokens of 'replace' must begin with a declaration of %0 of the same "
  "kind">;
def err_ti_decorator_declaration_only : Error<
  "%select{members are added to %1 only by the decorators of its definition, "
  "not by those of a declaration that only declares it|'on_finalize' applies "
  "to the definition of %1, not to a declaration that only declares it (use "
  "'on_definition')}0">;
def err_ti_on_class_completing_misplaced : Error<
  "'on_class_completing' applies to a decorator of a class definition or of a "
  "member">;
def err_ti_on_derived_not_class : Error<"'on_derived' applies to a class">;
def err_ti_work_queue_rounds : Error<
  "the work queue of %0 is not empty after %1 rounds">;
def note_ti_work_queue_again : Note<
  "%0 was attached again in the last round">;
def err_ti_on_finalize_result : Error<
  "a metafunction run by 'on_finalize' may return only 'keep', "
  "'define_outside', 'on_finalize', 'on_definition', 'on_derived' (for a "
  "class) and, for a class template, 'on_instantiation'">;
// Additions to a complete class by its own on_finalize metafunctions (T4-ADD;
// GCC "Additions to a complete class").
def err_ti_complete_class_addition : Error<
  "cannot add %select{a non-static data member|a virtual function|a function "
  "that overrides a virtual function|a constructor|a destructor|"
  "a copy assignment operator|a move assignment operator|"
  "a using-declaration}0 to the complete class %1">;
def note_ti_complete_class_since : Note<
  "%0 is complete since %select{its definition|it was instantiated}1">;
def err_ti_complete_class_hides : Error<
  "cannot add %q0 to the complete class %1: it would hide %q2 of its base "
  "%3">;
def err_ti_complete_class_redeclares : Error<
  "cannot add %q0 to the complete class %1: %2 is already declared in it">;
def note_ti_complete_class_new_names : Note<
  "a complete class gets only names that are new to it and its bases">;
def err_ti_decorator_macro_mixed : Error<
  "%0 names decorator macros and other functions">;
def err_ti_decorator_macro_not_macro : Error<
  "%0 is not a decorator macro: a 'consteval' function "
  "'std::meta::token_sequence (std::meta::token_sequence, std::meta::info)'">;
def err_ti_decorator_macro_depth : Error<
  "decorator macros nested more than 256 deep">;
def err_ti_decorator_macro_expansion : Error<
  "the expansion of a decorator macro may contain only decorators and "
  "attributes">;

} // end of CategoryName
} // end of Component
