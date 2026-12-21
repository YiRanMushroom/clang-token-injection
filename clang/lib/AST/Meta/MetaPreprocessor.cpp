//===--- MetaPreprocessor.cpp - Preprocessor macros from code -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Preprocessor macros from code: __builtin_ti_preprocessor,
// __builtin_ti_preprocessor_query and __builtin_ti_preprocessor_text, for the
// <meta> functions of clang/lib/Headers/cxx/__meta/preprocessor.h.
//
// A context and its parts are Preprocessor reflections
// (clang/AST/ReflectionPreprocessor.h). Taking a context needs Sema (the
// point of the evaluation, the counter); preprocess needs the preprocessor
// (TokenInjectionSema::preprocess).
//
//===----------------------------------------------------------------------===//

#include "MetaEval.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/ReflectionPreprocessor.h"
#include "clang/AST/TokenInjectionSema.h"
#include "clang/AST/TokenSequence.h"
#include "clang/Basic/DiagnosticMeta.h"

using namespace clang;
using namespace clang::meta;

using Part = ReflectedPreprocessorPart;

/// The argument \p R as the part \p Kind: null for the null reflection (none);
/// an error (exception) for any other reflection.
static bool getPart(MetaContext &Ctx, ReflectionValue R, Part::PartKind Kind,
                    StringRef Fn, const Part *&Out) {
  Out = nullptr;
  if (R.isNull())
    return true;
  if (R.isPreprocessor() && R.castAsPreprocessor()->getPart() == Kind) {
    Out = R.castAsPreprocessor();
    return true;
  }
  StringRef Expected = Kind == Part::Context ? "a preprocessor context"
                       : Kind == Part::MacroDefinitions ? "macro definitions"
                       : Kind == Part::TranslationUnit  ? "a translation unit"
                                                        : "an evaluation place";
  Ctx.fail(diag::note_meta_library_error)
      << ("cannot pass " + describeReflection(R) + " to '" + Fn +
          "': it takes " + Expected + " or 'std::meta::info{}'")
             .str();
  return false;
}

/// The effects host, failing as the other builtins of effects do without one.
static TokenInjectionSema *requireHost(MetaContext &Ctx) {
  TokenInjectionSema *TIS = Ctx.getEffectsHost();
  if (!TIS && Ctx.getEvaluatorKind() == EvaluatorKind::Classic)
    Ctx.failUnsupported();
  return TIS;
}

/// 4 (d, tu, pl, s): preprocess, the token sequence s with the macros of
/// the parts d, tu and pl replaced.
static bool preprocess(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                       APValue &Result) {
  const Part *Defs, *TU, *Place;
  if (!getPart(Ctx, Args[1].getReflection(), Part::MacroDefinitions,
               "preprocess", Defs) ||
      !getPart(Ctx, Args[2].getReflection(), Part::TranslationUnit,
               "preprocess", TU) ||
      !getPart(Ctx, Args[3].getReflection(), Part::EvaluationPlace,
               "preprocess", Place))
    return false;
  ReflectionValue Seq = Args[4].getReflection();
  if (!Seq.isTokenSequence()) {
    Ctx.failHard(diag::note_meta_library_error)
        << "cannot preprocess a reflection that is not a token sequence";
    return false;
  }
  // Nothing can be replaced: the tokens as they are.
  if (!Defs && !TU && !Place) {
    Result = APValue(Seq);
    return true;
  }
  TokenInjectionSema *TIS = requireHost(Ctx);
  if (!TIS)
    return false;
  std::string Error;
  const TokenSequence *Out =
      TIS->preprocess(Defs, TU, Place, Seq.castAsTokenSequence(),
                      Ctx.getMetafunctionCallRange().getBegin(), Error);
  if (!Out) {
    Ctx.fail(diag::note_meta_library_error)
        << ("cannot preprocess the tokens: " + Error);
    return false;
  }
  Result = APValue(ReflectionValue::makeTokenSequence(Out));
  return true;
}

/// 0 (): current_preprocessor_context. 1 (c): macro_definitions_of.
/// 2 (c): translation_unit_of. 3 (c): evaluation_place_of.
/// 4 (d, tu, pl, s): preprocess.
bool meta::evaluatePreprocessor(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                                APValue &Result) {
  int64_t Op = Args[0].getInt().getSExtValue();
  ASTContext &C = Ctx.getASTContext();
  switch (Op) {
  case 0: {
    TokenInjectionSema *TIS = requireHost(Ctx);
    if (!TIS)
      return false;
    SourceLocation Point = TIS->getPreprocessorPoint(Ctx.getEvaluationLoc());
    Result = APValue(ReflectionValue::makePreprocessor(Part::createLive(
        C, Part::Context, Point, TIS->getPreprocessorCounter())));
    return true;
  }
  case 1:
  case 2:
  case 3: {
    static const char *const Names[] = {
        "macro_definitions_of", "translation_unit_of", "evaluation_place_of"};
    const Part *Ctxt;
    if (!getPart(Ctx, Args[1].getReflection(), Part::Context, Names[Op - 1],
                 Ctxt))
      return false;
    Result = APValue(Ctxt ? ReflectionValue::makePreprocessor(Ctxt->getPartOf(
                                C, static_cast<Part::PartKind>(Op)))
                          : ReflectionValue());
    return true;
  }
  case 4:
    return preprocess(Ctx, Args, Result);
  }
  Ctx.failHard(diag::note_meta_library_error)
      << "unknown operation of __builtin_ti_preprocessor";
  return false;
}

/// 0 (d): the number of macros of d (preprocessor_definitions).
/// 1 (d, s, n): the macro of d named by the string s of length n: -1 none,
/// 0 object-like, 1 function-like (gtl::import_macro).
bool meta::evaluatePreprocessorQuery(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                                     APValue &Result) {
  const Part *Defs;
  if (!getPart(Ctx, Args[1].getReflection(), Part::MacroDefinitions,
               "preprocessor_definitions", Defs))
    return false;
  if (Args[0].getInt().getSExtValue() == 1) {
    std::string Name;
    if (!Ctx.readString(2, Args[3].getInt().getZExtValue(), Name))
      return false;
    int64_t Kind = -1;
    if (Defs)
      for (const Part::Definition &D :
           Defs->getDefinitions(Ctx.getASTContext())) {
        // The name only: a function-like macro is listed with its
        // parameters ("SQ(x)"), which are not part of its name.
        StringRef N = D.Name;
        size_t Paren = N.find('(');
        if (N.take_front(Paren) == Name) {
          Kind = Paren == StringRef::npos ? 0 : 1;
          break;
        }
      }
    Result = Ctx.makeInt(static_cast<uint64_t>(Kind));
    return true;
  }
  Result =
      Ctx.makeInt(Defs ? Defs->getDefinitions(Ctx.getASTContext()).size() : 0);
  return true;
}

/// 0 (d, i): the name of the i-th macro of d. 1 (d, i): its replacement.
bool meta::evaluatePreprocessorText(MetaContext &Ctx, ArrayRef<MetaArg> Args,
                                    APValue &Result) {
  int64_t Op = Args[0].getInt().getSExtValue();
  const Part *Defs;
  if (!getPart(Ctx, Args[1].getReflection(), Part::MacroDefinitions,
               "preprocessor_definitions", Defs))
    return false;
  ArrayRef<Part::Definition> All =
      Defs ? Defs->getDefinitions(Ctx.getASTContext())
           : ArrayRef<Part::Definition>();
  int64_t I = Args[2].getInt().getSExtValue();
  if (I < 0 || static_cast<uint64_t>(I) >= All.size()) {
    Ctx.failHard(diag::note_meta_library_error)
        << "preprocessor definition index out of range";
    return false;
  }
  Result = Ctx.makeStaticString(Op == 0 ? All[I].Name : All[I].Replacement,
                                Ctx.getASTContext().CharTy);
  return true;
}
