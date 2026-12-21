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
// std::meta::warning_at.
def MetaDiagnostics : DiagGroup<"meta-diagnostics">;

let Component = "TokenInjection" in {
let CategoryName = "Token Injection Issue" in {

// Options.
def err_ti_option_requires_cxx26 : Error<
  "'%0' requires '-std=c++26' or later">;
def err_ti_option_not_in_objc : Error<
  "'%0' is not supported in Objective-C or Objective-C++">;

// Parsing injected tokens.
def err_ti_injected_pragma_changes_macros : Error<
  "cannot inject '#pragma %0', which changes macros">;
def err_ti_no_parser : Error<
  "cannot parse injected tokens here: no parser is available">;
def err_ti_inject_into_enclosing_class : Error<
  "cannot inject declarations into class %0 while its nested class %1 is "
  "being defined">;
def err_ti_tokens_after_injected_expression : Error<
  "extra tokens after the injected expression">;
def err_ti_operator_expansion_not_expression : Error<
  "the expansion of operator macro %0 is not one expression">;
def err_ti_unexpected_injected_token : Error<
  "unexpected token in injected tokens">;

// Injection.
// Block expressions.
def err_ti_value_part_missing : Error<
  "%select{an 'if' with a value has no 'else'|a 'switch' with a value has no "
  "'default' label}0">;
def err_ti_return_void_decl : Error<
  "%select{'operator return void' must be a static member function|"
  "'operator return void' must have no parameters|"
  "'operator return void' must return %1, its class}0">;
def err_ti_value_switch_enum_missing : Error<
  "a 'switch' with a value on %0 has no 'default' label and does not handle "
  "%1">;
def err_ti_value_switch_group : Error<
  "the last case group of a 'switch' with a value gives no value">;
def err_ti_value_switch_break : Error<
  "a 'switch' with a value cannot be left with 'break'">;
def err_ti_block_expr_return : Error<
  "'return' in a block expression outside a function">;
def note_ti_input : Note<
  "%select{the argument is not a place in the current input|the compiler has "
  "read past the place|the place is at the end of the input|the token at the "
  "place is not an opening bracket|the second place is before the first|the "
  "place is not in the input of this evaluation|the tokens to remove do not "
  "have paired brackets}0">;
def err_ti_wellformed_in_decorator : Error<
  "'%0' cannot be called in a decorator or a hook">;
def note_ti_inject_outside_block : Note<
  "'%0' not evaluated from 'consteval' block">;
def note_ti_inject_bad_target : Note<
  "first argument of 'queue_injection' does not represent a namespace or a "
  "class">;
// Edits of entities (__builtin_ti_edit).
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
  "%0 is declared in its class without 'inline'">;
def note_ti_set_initializer_spec_param : Note<
  "the default arguments of the specialization %0 are those of its template">;
def note_ti_self_edit_not_own : Note<
  "'%0' can change only the declaration being decorated, while its "
  "decorators run">;
def note_ti_remove_bad_reflection : Note<
  "'remove' needs a reflection of an annotation">;
def note_ti_remove_not_decorator : Note<
  "only a decorator of %0 may remove its annotations">;
def note_ti_annotate_bad_entity : Note<
  "first argument of 'annotate' does not represent a class, enumeration, "
  "variable, function, function parameter, namespace, enumerator or "
  "non-static data member">;
def note_ti_annotate_bad_value : Note<
  "second argument of 'annotate' does not represent a value">;
// define_base / add_base.
def note_ti_define_base_not_type : Note<
  "first argument of 'define_base' does not represent a type">;
def note_ti_define_base_bad_access : Note<
  "invalid access in 'base_options'">;
def note_ti_base_not_class : Note<
  "base type %0 fails to be a struct or class type">;
def note_ti_add_base_not_class : Note<
  "first argument of 'add_base' does not represent a class">;
def note_ti_add_base_not_open : Note<
  "class %0 is %select{already complete|not being defined}1">;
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
  "only a user-provided constructor uses the initializer of a base added by "
  "'add_base'%select{|}0">;
def err_ti_inject_into_class : Error<
  "cannot inject declarations into class %0">;
def note_ti_cannot_inject_into_class : Note<
  "%0 %select{has no definition|is a lambda's closure type|is a local class|"
  "is a template or a member of one|has no name}1">;
def err_ti_injection_closes_definition : Error<
  "injected tokens close the %select{class|function|namespace}0 definition "
  "in which they are injected">;
def err_ti_injection_unexpected_close_brace : Error<
  "unexpected '}' in injected token sequence">;
// Tokens produced by metaprogramming cannot change the module structure of the
// translation unit.
def err_ti_injected_module_decl : Error<
  "cannot inject %select{a module-declaration|an import-declaration}0">;
// One level of the expansion chain of a diagnostic in injected tokens (the
// kind is SrcMgr::ExpansionKind minus one; the call of an operator macro is
// named by its operator).
// After a diagnostic on tokens of tokenize with a text_origin, at the call.
def note_ti_text_origin : Note<"in tokens made by tokenize here">;
def note_ti_expansion : Note<
  "%select{in expansion of %select{macro|operator macro}2 '%1'|"
  "in token sequence injected here|"
  "in code queued by at_runtime here|in body set here by set_body|"
  "in initializer set here by set_initializer}0">;
def note_ti_meta_exception_thrown : Note<"thrown here">;
def note_ti_expansions_skipped : Note<
  "(skipping %0 expansions in backtrace; use -fmacro-backtrace-limit=0 to "
  "see all)">;

// Source locations of injected tokens.
def warn_ti_injection_locations_exhausted : Warning<
  "too many injected tokens; injected code is no longer traced in "
  "diagnostics">, InGroup<TokenInjectionLocations>;

// Test-only hooks (-fti-test-hooks).
def err_ti_test_hook_failed : Error<"token injection test hook: %0">;
def note_ti_test_hook : Note<"token injection test hook: %0">;

// Token sequence literals and interpolation (T1).
def err_ti_literal_unclosed : Error<
  "token sequence literal is missing its closing '}'">;
def err_ti_literal_requires_meta : Error<
  "token sequence literal used before '%0' is declared">;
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
  "expected '(' after '\\' in a token sequence literal">;
def err_ti_interp_comma : Error<
  "an interpolator takes one expression, not a comma expression">;
def err_ti_interp_level : Error<
  "this interpolator belongs to the literal %0 %plural{1:level|:levels}0 "
  "outward, but only %1 %plural{1:literal encloses|:literals enclose}1 the "
  "one it is in">;
def note_ti_interp_level : Note<
  "each '^' after the backslash goes one literal outward">;
// Operator macros are found by lookup around the expression and
// through the operand types, never in the class of an operand.
def err_ti_operator_macro_member : Error<
  "operator macro %0 declared in a class must be a friend">;
def err_ti_interp_separator_without_pack : Error<
  "a separator after ';' needs a pack expansion '...' before it">;
def err_ti_interp_extra_separator : Error<
  "an interpolation has at most one separator">;
// An operand that std::meta::__interpolable rejects.
def err_ti_interp_not_interpolable : Error<
  "cannot interpolate value of type %0 into a token sequence">;
def note_ti_interp_reflect_constant : Note<
  "only a token sequence, a token or a reflection can be interpolated">;

// Token sequence builtins (notes of a failed constant evaluation).
def note_ti_cannot_become_token : Note<"%0 cannot become a token">;
def note_ti_decl_of_kind : Note<
  "'std::meta::decl_of' takes a class, an enumeration, an alias, a variable, "
  "a data member, a function, a namespace, a namespace alias or a template">;
def note_ti_invalid_identifier : Note<"'%0' is not a valid identifier">;
def note_ti_first_piece_not_string : Note<
  "the first argument must be a string">;
def note_ti_bad_piece : Note<"arguments must be strings or integers">;
def note_ti_bad_string_kind : Note<
  "wide, UTF-16 and UTF-32 strings can be pieces only of str_lit, all of "
  "one kind">;
def note_ti_tokenize_failed : Note<
  "cannot tokenize '%0': %select{stray '%2' in program|"
  "missing terminating %2 character}1">;
def note_ti_expected_token_sequence : Note<
  "expected a token sequence%select{|, but got %1}0">;
def note_ti_expected_one_token : Note<
  "expected exactly one token, but got %0">;
def note_ti_bad_token_operation : Note<
  "%0: %1 is not a valid operation">;
def note_ti_not_literal_token : Note<
  "the token is not an integer, floating, character or boolean literal">;
def note_ti_not_entity_token : Note<
  "the token is not %select{an entity|a value}0 token">;
def err_ti_bad_token_builtin_call : Error<
  "%0: %1">;

// Token reflections (the what() texts of their std::meta::exception).
def note_ti_tokrefl_not_kind : Note<
  "reflection does not represent a %select{function parameter|non-static data "
  "member|function|class|class definition|function body|declaration whose "
  "tokens are recorded (a decorated declaration)|variable, non-static data "
  "member or function parameter|consteval function or function template "
  "that takes two token sequences and returns one and is not a non-static "
  "member function (the implementation of a macro)}0">;
def note_ti_tokrefl_not_written : Note<
  "%select{parameter has no default argument|member has no default member "
  "initializer|function has no body|class has no definition}0 written in this "
  "translation unit">;
def note_ti_tokrefl_body_not_parsed : Note<
  "the body of member function '%0' is not available before the end of its "
  "class">;
def err_ti_splice_token_reflection : Error<
  "cannot splice a reflection of a %select{function body|class definition}0">;

// Native code built from source (NativeBuildCache).
def err_native_source_no_driver : Error<
  "cannot build native sources: the compiler's own "
  "executable is not known">;
def err_native_source_read : Error<"cannot read native source '%0': %1">;
def err_native_source_run : Error<
  "cannot run '%0' to %select{compile %2|link the native library}1: %3">;
def err_native_source_compile : Error<"failed to compile %0">;
def err_native_source_link : Error<"failed to link the native library">;
def note_native_source_output : Note<"%select{compiler|linker}0 output: %1">;
def err_native_source_store : Error<
  "cannot write %select{the object of %1|the native library}0 to '%2': %3">;
def err_native_source_locked : Error<
  "timed out after %1 minutes waiting for another compiler to build %0 (lock "
  "file '%2')">;
def remark_native_source : Remark<
  "%select{%1|native library '%1'}0: %select{found in the cache|"
  "compiling: %3|linking|built by another compiler}2">,
  InGroup<DiagGroup<"native-source">>, DefaultRemark, ShowInSystemHeader;

// Native compile-time code (SemaNative.cpp).
def err_native_decorate_kind : Error<
  "decorator '%select{native_consteval|native_consteval_implementation}0' "
  "%select{cannot be applied to a member function|requires a 'consteval' "
  "function|requires a function that is not 'consteval'|requires a function "
  "declared without a body|only applies to "
  "functions}1">;
def err_native_no_code : Error<"no native code was given for native function '%0'">;
def err_native_library_out_of_date : Error<
  "native library for module '%0' is out of date">;
def note_native_module_out_of_date : Note<
  "native module file '%0' is older than '%1'">;
def note_native_library_missing : Note<
  "native library '%0' does not exist">;
def note_native_module_none : Note<
  "no native module file was given for module '%0'">;
def err_native_module_name : Error<
  "cannot read the module name of native module file '%0'">;
def err_native_module_version : Error<
  "native module file '%0' was built by a different compiler (%1) than this "
  "one (%2)">;
def err_native_module_standard : Error<
  "native module file '%0' was built with '-std=%1' but this compilation "
  "uses '-std=%2'">;
def err_native_no_function : Error<
  "native function '%0' has no definition in the native code">;
def err_native_no_signature : Error<
  "native function '%0' has no definition of type '%1' in the native code">;
def note_native_candidate : Note<"'%0' is defined with type '%1'">;
def err_native_load : Error<"cannot load native library '%0': %1">;
def err_native_load_needed : Error<
  "cannot load '%0', needed by native library '%1': %2">;

def err_native_no_type_arg : Error<
  "no type named '%0' in the native code, for a template argument of native "
  "function '%1'">;
def err_native_targets_differ : Error<
  "native module files '%0' and '%2' are built for different targets "
  "(%1 and %3)">;
def err_native_msvc_runtime : Error<
  "%select{native module file|native library}0 '%1' is built for the static "
  "MSVC runtime (/MT)">;
def err_native_msvc_runtime_mixed : Error<
  "%select{native module file|native library}0 '%1' is built for the "
  "%select{release|debug}2 MSVC runtime and the native code for the "
  "%select{release|debug}3 one">;
def err_native_implib : Error<
  "cannot create an import library for native library '%0': %1">;
def err_native_entry : Error<"native library '%0' does not define '%1'">;
def err_native_wire : Error<
  "%select{cannot pass argument of type '%1' to|cannot return value of type "
  "'%1' from|cannot throw exception of type '%1' out of|cannot call}0 native "
  "function '%2'">;
def note_native_wire : Note<
  "%select{'std::meta::wire<%1>::from'|'std::meta::wire<%1>::to'|"
  "'std::meta::wire<%1>::to'|the native code}0 threw 'std::meta::bad_wire': "
  "%2">;
def note_native_targ : Note<
  "%0 is a %select{pointer|reference|null pointer}1 type">;
def note_native_msvc_runtime : Note<
  "%select{a native library and the code generated for a native function "
  "pass C++ objects to each other across DLLs, which needs the DLL runtime|"
  "objects passed between them are allocated and freed on different heaps}0">;
def err_native_targ : Error<
  "cannot pass template argument of type %1 to native function '%0'">;
def err_native_no_type : Error<"no template named '%0' in the native code">;
def err_native_exception : Error<
  "cannot throw exception %select{|of type '%2' }1out of native function '%0'">;
def remark_native_calls_not_run : Remark<
  "native calls are not run here (-fnative-calls=%select{none|isolated}0"
  "%select{|: the helper process for them, clang-native-helper, is not "
  "next to this program}0); what depends on their results is left out">,
  InGroup<DiagGroup<"native-calls">>, DefaultRemark, ShowInSystemHeader;
def err_native_helper : Error<
  "%select{call of native function '%1' ended the helper process|the helper "
  "process for native calls failed: %1|call of native function '%1' was "
  "stopped because the parse was abandoned}0">;
def err_native_crashed : Error<
  "call of native function '%0' ended with an unhandled exception (%1)">;
def err_native_helper_missing : Error<
  "helper program '%0' for '-fnative-calls=isolated' does not exist">;
def warn_native_policy_not_granted : Warning<
  "in-process native calls requested by module '%0' are not allowed by "
  "'-fnative-calls=isolated'">,
  InGroup<DiagGroup<"native-policy-not-granted">>;
def warn_native_policy_unused : Warning<
  "execution policy request has no effect: module '%0' has no native code">,
  InGroup<DiagGroup<"native-policy-unused">>;
def err_native_policy_outside_interface : Error<
  "cannot call 'std::meta::native::request_execution_policy' outside a "
  "module interface unit">;
def err_native_policy_conflict : Error<
  "conflicting execution policies '%select{in_process|isolated}1' and "
  "'%select{in_process|isolated}2' requested for module '%0'">;
def note_native_policy_requested : Note<
  "'%select{in_process|isolated}0' requested here">;
def note_ti_native_call_failed : Note<
  "the native call of '%0' failed">;
def note_ti_native_decorate_failed : Note<"%0 failed">;
def err_native_ref_misuse : Error<
  "'__builtin_ti_native_ref': %0">;

// Raw-token macro calls name!(...).
def err_ti_macro_not_consteval : Error<
  "%0, which is not 'consteval', is not a macro">;
def err_ti_macro_bad_result : Error<
  "macro %0 does not return a 'std::meta::token_sequence'">;
def err_ti_macro_not_constant : Error<
  "expansion of macro %0 is not a constant expression">;
def err_ti_macro_unterminated : Error<"unterminated macro argument">;
def err_ti_macro_mismatched_bracket : Error<
  "mismatched '%0' in macro argument">;
def err_ti_expansion_depth : Error<
  "nested macro expansions and injections exceeded maximum depth of %0">;
def err_ti_paren_block_dependent : Error<
  "'%0' is not a constant expression">;
def err_ti_bracket_rule : Error<
  "this '%0' cannot pair with a '%1' %select{written in the source|"
  "introduced by a consteval block or a macro}2">;
def note_ti_bracket_rule_open : Note<"the '%0' is here">;
def note_ti_macro_query_outside_call : Note<
  "'%0' not evaluated in the expansion of a macro call">;
def err_ti_macro_receiver_unavailable : Error<
  "the tokens of the receiver of macro %0 are not available here">;
// Macros are not members; a class has friend macros.
def err_ti_macro_no_friend_macro : Error<
  "%0 has no friend macro named %1">;
def err_ti_macro_friend_both : Error<
  "%0 has both a raw-token macro and expression macros named %1 as friends">;

// Expression and operator macros. %select{expression|operator}0.
def err_ti_macro_decl_expected_impl : Error<
  "expected '= implementation' after the parameters of "
  "%select{expression|operator}0 macro %1">;
def err_ti_macro_decl_empty_impl : Error<
  "expected the implementation function of %select{expression|operator}0 "
  "macro %1">;
def err_ti_macro_decl_after_impl : Error<
  "expected ';' after the implementation function of "
  "%select{expression|operator}0 macro %1">;
def err_ti_guide_constructor_not_read : Error<
  "constructor '%0' of %1 is not the one its deduction guide was made from">;
def note_ti_guide_constructor : Note<
  "constructor declared here in the template definition">;
def err_ti_macro_decl_bad_impl : Error<
  "the implementation of %select{expression|operator}0 macro %1 is not a "
  "'consteval' function 'std::meta::token_sequence "
  "(std::meta::token_sequence, std::meta::token_sequence)'">;
def err_ti_plain_macro_params : Error<
  "a macro declared without '!' takes the parameter list '(...)'">;
def err_ti_plain_receiver_dependent : Error<
  "a call of the macro %0 declared without '!' whose receiver depends on a "
  "template parameter is not implemented yet">;
def err_ti_plain_macro_late : Error<
  "%0 is a macro declared without '!'%select{ that is not visible where the "
  "template is defined|, and not a call in an expansion of itself}1">;
def err_ti_plain_macro_conflict : Error<
  "redefinition of %0">;
def err_ti_operator_macro_arrow : Error<
  "an operator macro cannot be %0">;
def err_ti_macro_expr_use : Error<
  "%select{expression macro %0 is used without '!'|operator macro %0 cannot "
  "be used by name}2">;
def err_ti_macro_expr_other_form : Error<
  "'%0' is declared only for calls %select{with|without}1 a receiver">;
def err_ti_macro_expr_no_match : Error<
  "no matching macro for call to %0">;
def err_ti_macro_expr_ambiguous : Error<
  "call to macro %0 is ambiguous">;
def err_ti_macro_deleted : Error<
  "the chosen declaration of %0 is deleted">;
def err_ti_macro_undeclared : Error<"no macro named %0">;
def warn_ti_hidden_by_added_member : Warning<
  "'%0' refers to '%1', not to the member '%0' that %select{decorator '%4'|a "
  "consteval block|an on_derived hook}3 adds to %2">,
  InGroup<DiagGroup<"gcpp-hidden-by-added-member">>;
def note_ti_added_member : Note<"%0 is added here">;
def err_ti_uncaptured_in_expansion : Error<
  "%select{the expansion of macro %1|the expansion of operator macro %1|"
  "tokens injected here}0 use%select{s|s|}0 %2, which this lambda does not "
  "capture">;
def note_ti_lambda_scan_capture : Note<
  "%0 is captured because the body of this lambda names it">;
def err_ti_macro_mixed_position : Error<
  "argument %0 of the call of macro %1 is '...' in a declaration found for "
  "the call %select{and has a written type in another|but was analyzed to "
  "look up the macro}2">;
def note_ti_macro_position_dots : Note<"'...' at argument %0">;
def note_ti_macro_position_typed : Note<"a written type at argument %0">;
def err_ti_macro_redeclared : Error<
  "macro %0 is already declared with the same parameters">;
def err_ti_macro_expr_bad_arguments : Error<
  "the arguments of expression macro %0 are not expressions">;
def err_ti_macro_expr_dependent : Error<
  "call to macro %0 cannot be expanded where %select{the choice of the macro "
  "depends|its template arguments depend}1 on a template parameter">;
def err_ti_macro_keyword_name : Error<
  "a macro cannot be named '%0!'">;
def err_ti_macro_impl_dependent : Error<
  "call to macro %0 cannot be expanded in a template definition">;
def note_ti_macro_impl : Note<
  "the implementation of macro %0 depends on a template parameter">;
def err_ti_macro_name_dependent : Error<
  "the name of macro %0 depends on a template parameter">;
def err_ti_macro_reflected : Error<
  "cannot take the reflection of macro %0">;
def note_ti_macro_of_name : Note<
  "%0 is a macro">;

// The hiding marker auto new v = f(v);.
def err_ti_hiding_marker_misplaced : Error<
  "new can only mark a variable declared in a block scope of a function "
  "body">;

// Decorators @d declaration.
def err_ti_decorator_expected_name : Error<
  "expected a name or '(' after '@'">;
def err_ti_static_block_exported : Error<
  "a static block cannot be exported">;
def err_ti_decorator_after_export : Error<
  "a decorator cannot follow 'export'">;
def err_ti_decorator_grammar : Error<
  "invalid decorator">;
def note_ti_decorator_grammar : Note<
  "a decorator is a name, possibly qualified and with template arguments, "
  "followed by at most one call or one braced-init-list">;
def note_ti_macro_keyword_name : Note<"'%0' may be followed by an operand">;
def note_ti_paren_block_dependent : Note<
  "%select{%1 is a template parameter|the type of '%0' depends on a template "
  "parameter|%1 depends on a template parameter}2">;
def err_ti_decorator_scope_continues : Error<
  "'::' after the decorator continues its qualified name, which does not "
  "name anything">;
def err_ti_decorator_both_kinds : Error<
  "the decorator names functions of both kinds, one taking an 'info' and "
  "one taking a token sequence">;
def err_ti_decorator_no_declaration : Error<
  "a decorator must be followed by a declaration">;
def err_ti_decorator_on_parameter : Error<
  "a %select{decorator that takes tokens|macro}0 on a parameter of a function "
  "in a template is not supported yet">;
def err_ti_written_parameters_mismatch : Error<
  "the definition of %0 outside its class does not write the rewritten "
  "parameters with the tokens of its declaration">;
def note_ti_written_parameters : Note<
  "%select{the declaration rewrites these parameters|the declaration rewrites "
  "no parameter}0">;
def err_ti_parameter_rewrite_of_template : Error<
  "cannot apply a %select{token decorator|macro}0 to a parameter of "
  "%select{function template %2|a generic lambda}1">;
def note_ti_parameter_rewrite_of_template : Note<
  "template argument deduction uses the parameters of the template">;
def err_ti_decorator_function_type_parameter : Error<
  "cannot decorate a parameter of a function type">;
def note_ti_decorator_function_type_parameter : Note<
  "the decorator receives the reflection of a function's parameter">;
def err_ti_decorator_no_entity : Error<
  "%select{a using-declaration|a using-directive|a using-enum-declaration|an "
  "explicit instantiation|a static_assert-declaration|a friend declaration "
  "without a class-key|a deduction guide}0 cannot be decorated">;
def err_ti_on_substitution_misplaced : Error<
  "'on_substitution' applies to a template">;
def err_ti_on_substitution_bad_return : Error<
  "an 'on_substitution' function must return 'void' or 'decorator_result', "
  "not %0">;
def err_ti_on_substitution_result_unsupported : Error<
  "the result of an 'on_substitution' function %select{for an alias template "
  "that does not name a class template specialization|waiting in an AST file "
  "for its specialization's instantiation}0 is not implemented yet">;
def note_ti_on_substitution_applied : Note<
  "the function is applied by 'on_substitution' here">;
def err_ti_alias_specialization_result : Error<
  "a decorator of a specialization of the alias template %0 cannot return "
  "'%1'">;
def err_ti_on_instantiation_misplaced : Error<
  "'on_instantiation' applies to a template%select{|, not to a "
  "specialization}0">;
def err_ti_decorated_multiple_declarators : Error<
  "a decorated declaration must declare a single entity">;
def err_ti_decorator_result_undeclared : Error<
  "decorator used before 'std::meta::decorator_result' is declared">;
def err_ti_decorator_bad_return : Error<
  "a decorator must return 'std::meta::decorator_result', not %0">;
def err_ti_metafunction_bad_return : Error<
  "a metafunction run by a decorator result must return 'void' or "
  "'std::meta::decorator_result', not %0">;
// A std::meta::exception that escapes a consteval block, a decorator call,
// a macro or a constant initializer. The note is what the evaluation
// reports, at the throw (not shown: %2 the entity the exception carries, its
// from(), or null; %3 the raw location its where() names, or 0; %4 whether
// that location is in the function that threw); the caller turns it into
// the error at where(), with the message as its text, and a note at
// from().
def note_ti_uncaught_meta_exception : Note<
  "uncaught exception of type %0: '%1'">;
def err_ti_meta_exception_escaped : Error<"%0">;
def note_ti_meta_exception_from : Note<
  "the exception is about %0, declared here">;
def err_ti_decorator_not_constant : Error<
  "the call of the decorator is not a constant expression">;
def err_ti_decorator_result_malformed : Error<
  "malformed 'std::meta::decorator_result'">;
def err_ti_decorator_result_too_long : Error<
  "'std::meta::decorator_result' chain too long">;
def err_ti_define_outside_not_namespace : Error<
  "the target of 'define_outside' is not a namespace">;
def err_ti_add_members_not_class : Error<
  "'add_members' applies to the definition of a class">;
def err_ti_meta_function_depth : Error<
  "nested metafunctions applied with 'queue_meta_function' exceeded maximum "
  "depth of %0">;
def err_ti_decorator_injection_depth : Error<
  "nested declarations generated by decorators exceeded maximum depth of %0">;
def err_ti_add_members_complete : Error<
  "cannot add members to the complete class %0 with 'add_members'">;
def err_ti_decorator_action_unsupported : Error<
  "'%0' in a decorator result is not implemented yet">;
def err_ti_pack_in_specialization_members : Error<
  "naming the template parameter pack %0 in members added to a specialization "
  "is not implemented yet">;
def err_ti_static_block_jump : Error<
  "'%0' cannot be used in a static block outside a function or lambda nested "
  "in it">;
def note_ti_static_block_instantiation_here : Note<
  "in instantiation of a static block of %q0 requested here">;
def err_ti_static_block_return_value : Error<
  "a static block cannot return a value">;
def err_ti_static_block_local_class : Error<
  "a static block is not allowed in %select{a local|an unnamed}0 class">;
def err_ti_replace_function_specialization : Error<
  "a specialization of the function template %0 cannot be replaced">;
def err_ti_replace_not_own : Error<
  "'%0' may be returned only by a decorator of the entity itself">;
def err_ti_replace_combined : Error<
  "'replace' cannot be combined with '%0' in one result">;
def err_ti_replace_redeclaration : Error<
  "cannot replace %0: it was declared before this declaration">;
def note_ti_replace_earlier : Note<"earlier declaration of %0">;
def err_ti_replace_recursion : Error<
  "'replace' replaced %0 more than %1 times in a row">;
def err_ti_discard_not_allowed : Error<
  "'discard' cannot take away %select{a non-static data member|a virtual "
  "function|an anonymous union|a namespace|a specialization|a function "
  "parameter}0">;
def err_ti_replace_parameter : Error<
  "'replace' cannot replace a function parameter">;
def err_ti_discard_redeclaration : Error<
  "'discard' applies only at the first declaration of %0">;
def err_ti_replace_spec_decl_of : Error<
  "the declaration that replaces the specialization %0 begins with "
  "'std::meta::decl_of' of it (not %select{'template <>'|the name of its "
  "template}1)">;
def err_ti_replace_kind : Error<
  "the tokens of 'replace' must begin with a declaration of %0 of the same "
  "kind">;
def err_ti_decorator_declaration_only : Error<
  "a decorator of a declaration that is not a definition cannot add members "
  "to %0">;
def err_ti_on_class_completing_misplaced : Error<
  "'on_class_completing' applies to a decorator of a class definition or of a "
  "member">;
def err_ti_on_derived_not_class : Error<"'on_derived' applies to a class">;
def err_ti_work_queue_rounds : Error<
  "metafunctions run on %0 do not finish after %1 rounds">;
def note_ti_work_queue_again : Note<
  "%0 was attached again in the last round">;
def err_ti_on_finalize_result : Error<
  "a metafunction %select{run by 'on_finalize'|applied with "
  "'queue_meta_function'}1 cannot return '%0'">;
// Additions to a complete class by its own on_finalize metafunctions.
def err_ti_complete_class_addition : Error<
  "cannot add %select{a non-static data member|a virtual function|a function "
  "that overrides a virtual function|a constructor|a destructor|"
  "a copy assignment operator|a move assignment operator|"
  "a using-declaration|an assignment operator}0 to the complete class %1">;
def err_ti_limited_class_addition : Error<
  "cannot add %select{a non-static data member|a virtual function|a function "
  "that overrides a virtual function|a constructor|a destructor|"
  "a copy assignment operator|a move assignment operator|"
  "a using-declaration|an assignment operator}0 to %1 from a metafunction "
  "applied with "
  "'queue_meta_function'">;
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
  "nested decorator macros exceeded maximum depth of 256">;
def err_ti_decorator_macro_expansion : Error<
  "the expansion of a decorator macro may contain only decorators and "
  "attributes">;

// Native modules. %select index: 0 target,
// 1 native, 2 native and target.
def err_ti_version_word_twice : Error<"%0 is written twice">;
def err_ti_no_module_file_of_version : Error<
  "no module file of the %select{target|native}1 version of module '%0'">;
def err_ti_module_file_not_of_version : Error<
  "module file '%2' does not have the %select{target|native}1 version of "
  "module '%0'">;
def err_ti_no_native_import : Error<
  "there is no 'native import': a module's native version is seen only by "
  "the compiler; 'import' gives its target version">;
def err_ti_module_file_empty : Error<
  "module file '%0' is empty: the plan needs no compile of '%1'; module '%2' "
  "has %select{only the target version|only the native version|both "
  "versions}3">, DefaultFatal;
def err_ti_module_version_missing : Error<
  "module '%0' has no %select{target|native}1 version; it has only the "
  "%select{native|target}1 version">;
def err_ti_unit_version_not_in_module : Error<
  "this unit of module '%0' is in the "
  "%select{target version|native version|native and target versions}1, but "
  "module '%0' has %select{only the target version|only the native version|"
  "both versions}2">;
def err_ti_partition_version_not_in_module : Error<
  "partition '%0' is in the "
  "%select{target version|native version|native and target versions}1, but "
  "module '%2' has %select{only the target version|only the native version|"
  "both versions}3">;
def err_ti_global_module_fragment_version_words : Error<
  "the global module fragment is introduced for the "
  "%select{target version|native version|native and target versions}0, but "
  "the module declaration names the "
  "%select{target version|native version|native and target versions}1">;

} // end of CategoryName
} // end of Component
