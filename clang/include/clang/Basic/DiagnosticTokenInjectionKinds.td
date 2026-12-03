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

// Test-only hooks (-fti-test-hooks).
def err_ti_test_hook_failed : Error<"token injection test hook: %0">;
def note_ti_test_hook : Note<"token injection test hook: %0">;

} // end of CategoryName
} // end of Component
