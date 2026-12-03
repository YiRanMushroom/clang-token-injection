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

// Source locations of injected tokens.
def warn_ti_injection_locations_exhausted : Warning<
  "too many injected tokens; injected code is no longer traced in "
  "diagnostics">, InGroup<TokenInjectionLocations>;

// Test-only hooks (-fti-test-hooks).
def err_ti_test_hook_failed : Error<"token injection test hook: %0">;
def note_ti_test_hook : Note<"token injection test hook: %0">;

// Native macro libraries (the texts of the GCC implementation).
def err_native_library_load : Error<
  "cannot load native macro library: %0">;
def err_native_library_not_found : Error<
  "native macro library '%0' ('%1') not found">;
def note_native_library_searched : Note<"searched: %0">;
def note_native_library_no_dirs : Note<
  "no directory was searched; use '-fnative-macro-path='">;
def err_native_library_bad_name : Error<
  "'%0' is not a native macro library name (a name like 'mymacros', which is "
  "looked up as '%1')">;
def err_native_no_library : Error<
  "%0: no native macro library is loaded; use '-fnative-macro-lib=' or "
  "'std::meta::require_native_library'">;
def err_native_symbol_not_found : Error<
  "%0: %1 (symbol '%2') is not defined in %select{the native macro libraries "
  "required by 'std::meta::require_native_library' or imported modules|"
  "a library given with '-fnative-macro-lib='}3">;
def err_native_library_module_not_found : Error<
  "module '%0' requires the native macro library '%1' ('%2'), which was not "
  "found">;
def note_native_library_required_by : Note<
  "the library is required by module '%0'">;

} // end of CategoryName
} // end of Component
