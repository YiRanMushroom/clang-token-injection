//===--- SemaMetaTokens.cpp - Checks of the token sequence builtins -------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Checks of calls of __builtin_ti_token_seq, __builtin_ti_token_query,
// __builtin_ti_token_text and __builtin_ti_inject (BuiltinsTokenInjection.td;
// evaluated in clang/lib/AST/Meta/MetaTokens.cpp). They have custom type checking: the
// first argument is the operation, an integer constant; the shape of the
// others depends on it. SemaTokenInjection::CheckBuiltinFunctionCall routes
// the calls here.
//
//===----------------------------------------------------------------------===//

#include "SemaMetaImpl.h"
#include "clang/AST/Expr.h"
#include "clang/Basic/Builtins.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
#include "clang/AST/TokenRecorder.h"
#include "clang/Sema/Initialization.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaDecorator.h"
#include "clang/Sema/SemaTokenInjection.h"
#include "clang/Sema/Template.h"

using namespace clang;

namespace {
/// What an argument after the operation must be.
enum class ArgShape {
  Any,      // a value that the evaluation checks (pieces, values)
  Sequence, // std::meta::info, or a token_sequence or token object
  Info,     // std::meta::info
  Integer,
};
} // namespace

/// The arguments operation \p Op of \p BuiltinID takes after the operation:
/// fixed shapes in \p Shapes, or, if \p Variadic, any number of arguments of
/// the last shape after the fixed ones. False if there is no such operation.
static bool getOperationShape(unsigned BuiltinID, int64_t Op,
                              SmallVectorImpl<ArgShape> &Shapes,
                              bool &Variadic) {
  using S = ArgShape;
  Variadic = false;
  switch (BuiltinID) {
  case Builtin::BI__builtin_ti_token_seq:
    switch (Op) {
    case 0: // raw, pieces...
      Shapes.assign({S::Sequence, S::Sequence});
      Variadic = true;
      return true;
    case 1:
      return true;
    case 2:
      Shapes.assign({S::Sequence, S::Sequence});
      return true;
    case 3:
      Shapes.assign({S::Sequence, S::Integer, S::Integer});
      return true;
    case 4:
      Shapes.assign({S::Any});
      return true;
    case 5:
      Shapes.assign({S::Info});
      return true;
    case 6:
    case 7:
      Shapes.assign({S::Integer});
      return true;
    case 8:
    case 9:
    case 10:
      Shapes.assign({S::Any});
      Variadic = true;
      return true;
    case 11:
    case 12:
    case 13:
      Shapes.assign({S::Sequence});
      return true;
    case 14: // s, kind, message pieces...
      Shapes.assign({S::Sequence, S::Integer, S::Any});
      Variadic = true;
      return true;
    case 15: // current_input ()
      return true;
    case 16:
    case 17:
    case 18:
    case 20: // decl_of (r)
      Shapes.assign({S::Info});
      return true;
    case 19:
      Shapes.assign({S::Info, S::Info});
      return true;
    case 21: // file, n, line, column, pieces...
      Shapes.assign({S::Any, S::Integer, S::Integer, S::Integer, S::Any});
      Variadic = true;
      return true;
    default:
      return false;
    }
  case Builtin::BI__builtin_ti_token_query:
    if (Op < 0 || Op > 12)
      return false;
    Shapes.assign({Op == 6 ? S::Integer : S::Sequence});
    return true;
  case Builtin::BI__builtin_ti_token_text:
    if (Op < 0 || Op > 6)
      return false;
    Shapes.assign({Op == 3 ? S::Integer : S::Sequence});
    return true;
  case Builtin::BI__builtin_ti_edit_query:
    if (Op != 0)
      return false;
    Shapes.assign({S::Info}); // is_open (r)
    return true;
  case Builtin::BI__builtin_ti_inject:
    if (Op < 0 || Op > 5)
      return false;
    if (Op == 4)
      Shapes.assign({S::Info, S::Info}); // queue_meta_function (r, f)
    else if (Op == 5)
      Shapes.assign({S::Info}); // queue_resume_at (p)
    else if (Op == 1)
      Shapes.assign({S::Info, S::Sequence});
    else if (Op == 3)
      Shapes.assign({S::Sequence, S::Integer}); // at_runtime (s, d)
    else
      Shapes.assign({S::Sequence});
    return true;
  // Edits of entities (MetaTokens.cpp).
  case Builtin::BI__builtin_ti_edit:
    if (Op == 0)
      Shapes.assign({S::Info, S::Info, S::Integer}); // annotate (e, v, d)
    else if (Op == 1)
      Shapes.assign({S::Info, S::Integer, S::Integer}); // define_base (t, a, v)
    else if (Op == 2)
      Shapes.assign({S::Info, S::Info, S::Sequence}); // add_base (c, b, s)
    else if (Op == 3)
      Shapes.assign({S::Info}); // remove (r)
    else if (Op == 4)
      Shapes.assign({S::Info, S::Sequence}); // set_body (f, s)
    else if (Op == 5)
      Shapes.assign({S::Info, S::Sequence}); // set_initializer (v, s)
    else
      return false;
    return true;
  // Token reflections (MetaTokenReflections.cpp).
  case Builtin::BI__builtin_ti_token_reflection:
    if (Op < 0 || Op > 11)
      return false;
    if (Op == 4 || Op == 5 || Op == 11) // (b, i), (r, f)
      Shapes.assign({S::Info, S::Integer});
    else
      Shapes.assign({S::Info});
    return true;
  case Builtin::BI__builtin_ti_token_reflection_query:
    if (Op < 0 || Op > 3)
      return false;
    Shapes.assign({S::Info});
    return true;
  // Native compile-time code (MetaNative.cpp).
  case Builtin::BI__builtin_ti_native:
    if (Op == 0 || Op == 1 || Op == 4)
      Shapes.assign({S::Info, S::Any, S::Integer}); // (f, p, n)
    else if (Op == 2)
      Shapes.assign({S::Integer, S::Integer, S::Integer}); // (a, n, r)
    else if (Op == 3)
      Shapes.assign({S::Info}); // (f)
    else if (Op == 5)
      Shapes.assign({S::Info, S::Any, S::Integer, S::Integer}); // (f, p, n, i)
    else if (Op == 6)
      Shapes.assign({S::Info, S::Any, S::Integer}); // (c, p, n)
    else if (Op == 7)
      Shapes.assign({S::Integer, S::Integer}); // (a, n)
    else if (Op == 11)
      Shapes.assign({S::Any, S::Integer}); // (p, n)
    else if (Op == 8 || Op == 9)
      Shapes.assign({S::Info}); // (r)
    else if (Op == 10)
      Shapes.assign({S::Info, S::Any, S::Integer}); // (r, p, n)
    else if (Op == 13)
      Shapes.assign({S::Info, S::Integer, S::Any, S::Integer}); // (r, k, p, n)
    else if (Op == 12) // (p, n, line, column, mp, mn)
      Shapes.assign(
          {S::Any, S::Integer, S::Integer, S::Integer, S::Any, S::Integer});
    else if (Op == 14)
      Shapes.assign({S::Info, S::Info}); // (r, t)
    else if (Op == 15)
      Shapes.assign({S::Integer}); // (p)
    else
      return false;
    return true;
  case Builtin::BI__builtin_ti_native_type:
    if (Op == 0)
      Shapes.assign({S::Any, S::Integer}); // (p, n)
    else if (Op == 1)
      Shapes.assign({S::Integer}); // (h)
    else if (Op == 2)
      Shapes.clear(); // ()
    else if (Op == 3)
      Shapes.assign({S::Info, S::Any, S::Integer}); // (r, p, n)
    else if (Op == 4)
      Shapes.assign({S::Info, S::Info}); // (r, t)
    else
      return false;
    return true;
  // Modules (MetaModules.cpp).
  case Builtin::BI__builtin_ti_module:
    if (Op == 0)
      Shapes.clear(); // current_module ()
    else if (Op == 1)
      Shapes.assign({S::Info}); // reflect_module (s)
    else if (Op == 2)
      Shapes.assign({S::Info}); // add_module_export (r)
    else
      return false;
    return true;
  case Builtin::BI__builtin_ti_module_query:
    if (Op == 0)
      Shapes.assign({S::Info}); // is_exported (r)
    else if (Op == 1)
      Shapes.clear(); // is_native_module ()
    else
      return false;
    return true;
  // Preprocessor macros from code (MetaPreprocessor.cpp).
  case Builtin::BI__builtin_ti_preprocessor:
    if (Op == 0)
      Shapes.clear(); // current_preprocessor_context ()
    else if (Op >= 1 && Op <= 3)
      Shapes.assign({S::Info}); // (c)
    else if (Op == 4)
      Shapes.assign({S::Info, S::Info, S::Info, S::Info}); // (d, tu, pl, s)
    else
      return false;
    return true;
  case Builtin::BI__builtin_ti_preprocessor_query:
    if (Op == 0)
      Shapes.assign({S::Info}); // (d)
    else if (Op == 1)
      Shapes.assign({S::Info, S::Any, S::Integer}); // (d, s, n)
    else
      return false;
    return true;
  case Builtin::BI__builtin_ti_preprocessor_text:
    if (Op != 0 && Op != 1)
      return false;
    Shapes.assign({S::Info, S::Integer}); // (d, i)
    return true;
  // Macro calls (MetaTokens.cpp).
  case Builtin::BI__builtin_ti_macro_query:
    if (Op != 0)
      return false;
    Shapes.clear();
    return true;
  default:
    llvm_unreachable("token injection builtin without argument shapes: add "
                     "its case to getOperationShape");
  }
}

static bool hasShape(QualType T, ArgShape Shape) {
  switch (Shape) {
  case ArgShape::Any:
    return true;
  case ArgShape::Sequence:
    return T->isMetaInfoType() || T->isRecordType();
  case ArgShape::Info:
    return T->isMetaInfoType();
  case ArgShape::Integer:
    return T->isIntegerType();
  }
  llvm_unreachable("unknown argument shape");
}

bool clang::checkMetaTokenInjectionCall(Sema &S, unsigned BuiltinID,
                                        CallExpr *TheCall, bool &Handled) {
  if (!S.Context.BuiltinInfo.isTokenInjectionMetaBuiltin(BuiltinID))
    return false;
  Handled = true;
  if (S.checkArgCountAtLeast(TheCall, 1))
    return true;
  for (const Expr *Arg : TheCall->arguments())
    if (Arg->isTypeDependent() || Arg->isValueDependent())
      return false;

  llvm::APSInt OpVal;
  if (S.BuiltinConstantArg(TheCall, 0, OpVal))
    return true;
  int64_t Op = OpVal.getSExtValue();
  auto Error = [&](SourceLocation Loc, const Twine &Msg) {
    S.Diag(Loc, diag::err_ti_bad_token_builtin_call)
        << S.Context.BuiltinInfo.getQuotedName(BuiltinID) << Msg.str();
    return true;
  };

  SmallVector<ArgShape, 4> Shapes;
  bool Variadic;
  if (!getOperationShape(BuiltinID, Op, Shapes, Variadic))
    return Error(TheCall->getArg(0)->getExprLoc(),
                 "operation " + Twine(Op) + " does not exist");
  unsigned NumArgs = TheCall->getNumArgs() - 1;
  unsigned NumFixed = Variadic ? Shapes.size() - 1 : Shapes.size();
  if (NumArgs < NumFixed || (!Variadic && NumArgs != NumFixed))
    return Error(TheCall->getExprLoc(),
                 "operation " + Twine(Op) + " takes " +
                     (Variadic ? "at least " : "") + Twine(NumFixed) +
                     " argument" + (NumFixed == 1 ? "" : "s") +
                     " after the operation");

  for (unsigned I = 1, E = TheCall->getNumArgs(); I != E; ++I) {
    ExprResult Arg = S.DefaultFunctionArrayLvalueConversion(TheCall->getArg(I));
    if (Arg.isInvalid())
      return true;
    TheCall->setArg(I, Arg.get());
    ArgShape Shape = Shapes[std::min<size_t>(I - 1, Shapes.size() - 1)];
    QualType T = Arg.get()->getType();
    // A token_sequence or token object is passed by value: the evaluation
    // reads its first member, and cannot read through a glvalue.
    if (Shape == ArgShape::Sequence && T->isRecordType() &&
        Arg.get()->isGLValue()) {
      Arg = S.PerformCopyInitialization(
          InitializedEntity::InitializeTemporary(T.getUnqualifiedType()),
          Arg.get()->getExprLoc(), Arg.get());
      if (Arg.isInvalid())
        return true;
      TheCall->setArg(I, Arg.get());
    }
    if (!hasShape(T, Shape))
      return Error(Arg.get()->getExprLoc(),
                   "argument " + Twine(I + 1) + " of type '" + T.getAsString() +
                       "' is not " +
                       (Shape == ArgShape::Integer ? "an integer"
                        : Shape == ArgShape::Info
                            ? "a std::meta::info"
                            : "a token sequence"));
  }
  return false;
}

//===----------------------------------------------------------------------===//
// T7: token reflections, the Sema services (MetaSema)
//===----------------------------------------------------------------------===//

const TokenRecorder *MetaSemaImpl::getTokenRecorder() {
  // The recorder exists under -fproc-macro too; token reflections need
  // their own option.
  if (!S.getLangOpts().TokenReflections)
    return nullptr;
  return S.TokenInjection().getTokenRecorder();
}

bool MetaSemaImpl::isOpenEntity(const Decl *D) {
  return S.TokenInjection().decorators().isOpen(D);
}

const TokenSequence *MetaSemaImpl::getSetBody(const FunctionDecl *FD) {
  std::optional<SemaDecorator::GivenCode> B =
      S.TokenInjection().decorators().getSetBody(FD);
  return B ? B->Tokens : nullptr;
}

const TokenSequence *MetaSemaImpl::getSetInitializer(const Decl *D) {
  std::optional<SemaDecorator::GivenCode> G =
      S.TokenInjection().decorators().getSetInitializer(D);
  return G ? G->Tokens : nullptr;
}

const TokenRecorder *MetaSemaImpl::getTranslationUnitTokens() {
  return S.TokenInjection().getTokenRecorder();
}

bool MetaSemaImpl::substituteIntoSpecialization(QualType T,
                                                const CXXRecordDecl *Spec,
                                                bool Expand, SourceLocation Loc,
                                                SmallVectorImpl<QualType> &Out) {
  MultiLevelTemplateArgumentList Args = S.getTemplateInstantiationArgs(Spec);
  // Members of the pattern named in T (a member typedef) are found in Spec
  // from inside it, as when its members are instantiated.
  Sema::ContextRAII InSpec(S, const_cast<CXXRecordDecl *>(Spec),
                           /*NewThisContext=*/false);
  Sema::SFINAETrap Trap(S);
  auto SubstOne = [&] {
    QualType R = S.SubstType(T, Args, Loc, DeclarationName());
    if (R.isNull() || Trap.hasErrorOccurred())
      return false;
    Out.push_back(R);
    return true;
  };
  if (!Expand)
    return SubstOne();
  // T is the pattern of the expansion (a mem-initializer keeps the pattern
  // and the ellipsis apart).
  if (const auto *PE = T->getAs<PackExpansionType>())
    T = PE->getPattern();
  UnsignedOrNone N = S.getNumArgumentsInExpansion(
      S.Context.getPackExpansionType(T, std::nullopt), Args);
  if (!N)
    return false;
  for (unsigned I = 0; I != *N; ++I) {
    Sema::ArgPackSubstIndexRAII SubstIndex(S, I);
    if (!SubstOne())
      return false;
  }
  return true;
}
