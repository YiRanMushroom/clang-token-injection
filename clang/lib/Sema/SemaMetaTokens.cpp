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
// evaluated in clang/lib/AST/Meta/MetaTokens.cpp). They have custom type
// checking: the first argument is the operation, an integer constant; the shape
// of the others depends on it. SemaTokenInjection::CheckBuiltinFunctionCall
// routes the calls here.
//
//===----------------------------------------------------------------------===//

#include "SemaMetaImpl.h"
#include "clang/AST/Expr.h"
#include "clang/AST/TokenRecorder.h"
#include "clang/Basic/Builtins.h"
#include "clang/Basic/DiagnosticTokenInjection.h"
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

using ShapeList = SmallVectorImpl<ArgShape>;

/// The operations of __builtin_ti_token_seq.
static bool tokenSeqShape(int64_t Op, ShapeList &Out, bool &Variadic) {
  using S = ArgShape;
  switch (Op) {
  case 0: // raw, pieces...
    Out.assign({S::Sequence, S::Sequence});
    Variadic = true;
    return true;
  case 1:
  case 15: // current_input ()
    return true;
  case 2:
    Out.assign({S::Sequence, S::Sequence});
    return true;
  case 3:
    Out.assign({S::Sequence, S::Integer, S::Integer});
    return true;
  case 4:
    Out.assign({S::Any});
    return true;
  case 5:
  case 16:
  case 17:
  case 18:
  case 20: // decl_of (r)
    Out.assign({S::Info});
    return true;
  case 6:
  case 7:
    Out.assign({S::Integer});
    return true;
  case 8:
  case 9:
  case 10:
    Out.assign({S::Any});
    Variadic = true;
    return true;
  case 11:
  case 12:
  case 13:
    Out.assign({S::Sequence});
    return true;
  case 14: // s, kind, message pieces...
    Out.assign({S::Sequence, S::Integer, S::Any});
    Variadic = true;
    return true;
  case 19:
    Out.assign({S::Info, S::Info});
    return true;
  case 21: // file, n, line, column, pieces...
    Out.assign({S::Any, S::Integer, S::Integer, S::Integer, S::Any});
    Variadic = true;
    return true;
  default:
    return false;
  }
}

/// The operations of __builtin_ti_inject.
static bool injectShape(int64_t Op, ShapeList &Out) {
  using S = ArgShape;
  switch (Op) {
  case 0:
  case 2:
    Out.assign({S::Sequence});
    return true;
  case 1:
    Out.assign({S::Info, S::Sequence});
    return true;
  case 3: // at_runtime (s, d)
    Out.assign({S::Sequence, S::Integer});
    return true;
  case 4: // queue_meta_function (r, f)
    Out.assign({S::Info, S::Info});
    return true;
  case 5: // queue_resume_at (p)
    Out.assign({S::Info});
    return true;
  default:
    return false;
  }
}

/// The edits of entities (MetaTokens.cpp).
static bool editShape(int64_t Op, ShapeList &Out) {
  using S = ArgShape;
  switch (Op) {
  case 0: // annotate (e, v, d)
    Out.assign({S::Info, S::Info, S::Integer});
    return true;
  case 1: // define_base (t, a, v)
    Out.assign({S::Info, S::Integer, S::Integer});
    return true;
  case 2: // add_base (c, b, s)
    Out.assign({S::Info, S::Info, S::Sequence});
    return true;
  case 3: // remove (r)
    Out.assign({S::Info});
    return true;
  case 4: // set_body (f, s)
  case 5: // set_initializer (v, s)
    Out.assign({S::Info, S::Sequence});
    return true;
  default:
    return false;
  }
}

/// The operations of __builtin_ti_native (MetaNative.cpp).
static bool nativeShape(int64_t Op, ShapeList &Out) {
  using S = ArgShape;
  switch (Op) {
  case 0:
  case 1:
  case 4:  // (f, p, n)
  case 6:  // (c, p, n)
  case 10: // (r, p, n)
    Out.assign({S::Info, S::Any, S::Integer});
    return true;
  case 2: // (a, n, r)
    Out.assign({S::Integer, S::Integer, S::Integer});
    return true;
  case 3: // (f)
  case 8:
  case 9: // (r)
    Out.assign({S::Info});
    return true;
  case 5: // (f, p, n, i)
    Out.assign({S::Info, S::Any, S::Integer, S::Integer});
    return true;
  case 7: // (a, n)
    Out.assign({S::Integer, S::Integer});
    return true;
  case 11: // (p, n)
    Out.assign({S::Any, S::Integer});
    return true;
  case 12: // (p, n, line, column, mp, mn)
    Out.assign(
        {S::Any, S::Integer, S::Integer, S::Integer, S::Any, S::Integer});
    return true;
  case 13: // (r, k, p, n)
    Out.assign({S::Info, S::Integer, S::Any, S::Integer});
    return true;
  case 14: // (r, t)
    Out.assign({S::Info, S::Info});
    return true;
  case 15: // (p)
    Out.assign({S::Integer});
    return true;
  default:
    return false;
  }
}

/// The operations of __builtin_ti_native_type.
static bool nativeTypeShape(int64_t Op, ShapeList &Out) {
  using S = ArgShape;
  switch (Op) {
  case 0: // (p, n)
    Out.assign({S::Any, S::Integer});
    return true;
  case 1: // (h)
    Out.assign({S::Integer});
    return true;
  case 2: // ()
    Out.clear();
    return true;
  case 3: // (r, p, n)
    Out.assign({S::Info, S::Any, S::Integer});
    return true;
  case 4: // (r, t)
    Out.assign({S::Info, S::Info});
    return true;
  default:
    return false;
  }
}

/// The operations of __builtin_ti_preprocessor (MetaPreprocessor.cpp).
static bool preprocessorShape(int64_t Op, ShapeList &Out) {
  using S = ArgShape;
  if (Op == 0)
    Out.clear(); // current_preprocessor_context ()
  else if (Op >= 1 && Op <= 3)
    Out.assign({S::Info}); // (c)
  else if (Op == 4)
    Out.assign({S::Info, S::Info, S::Info, S::Info}); // (d, tu, pl, s)
  else
    return false;
  return true;
}

static bool tokenReflectionShape(int64_t Op, ShapeList &Out) {
  using S = ArgShape;
  if (Op < 0 || Op > 11)
    return false;
  if (Op == 4 || Op == 5 || Op == 11) // (b, i), (r, f)
    Out.assign({S::Info, S::Integer});
  else
    Out.assign({S::Info});
  return true;
}

static bool moduleShape(int64_t Op, ShapeList &Out) {
  if (Op == 0)
    Out.clear(); // current_module ()
  else if (Op == 1 || Op == 2)
    Out.assign({ArgShape::Info}); // reflect_module (s), add_module_export (r)
  else
    return false;
  return true;
}

static bool moduleQueryShape(int64_t Op, ShapeList &Out) {
  if (Op == 0)
    Out.assign({ArgShape::Info}); // is_exported (r)
  else if (Op == 1)
    Out.clear(); // is_native_module ()
  else
    return false;
  return true;
}

/// The arguments operation \p Op of \p BuiltinID takes after the operation:
/// fixed shapes in \p Out, or, if \p Variadic, any number of arguments of
/// the last shape after the fixed ones. False if there is no such operation.
static bool getOperationShape(unsigned BuiltinID, int64_t Op, ShapeList &Out,
                              bool &Variadic) {
  using S = ArgShape;
  Variadic = false;
  switch (BuiltinID) {
  case Builtin::BI__builtin_ti_token_seq:
    return tokenSeqShape(Op, Out, Variadic);
  case Builtin::BI__builtin_ti_token_query:
    if (Op < 0 || Op > 12)
      return false;
    Out.assign({Op == 6 ? S::Integer : S::Sequence});
    return true;
  case Builtin::BI__builtin_ti_token_text:
    if (Op < 0 || Op > 6)
      return false;
    Out.assign({Op == 3 ? S::Integer : S::Sequence});
    return true;
  case Builtin::BI__builtin_ti_edit_query:
    if (Op != 0)
      return false;
    Out.assign({S::Info}); // is_open (r)
    return true;
  case Builtin::BI__builtin_ti_inject:
    return injectShape(Op, Out);
  case Builtin::BI__builtin_ti_edit:
    return editShape(Op, Out);
  // Token reflections (MetaTokenReflections.cpp).
  case Builtin::BI__builtin_ti_token_reflection:
    return tokenReflectionShape(Op, Out);
  case Builtin::BI__builtin_ti_token_reflection_query:
    if (Op < 0 || Op > 3)
      return false;
    Out.assign({S::Info});
    return true;
  case Builtin::BI__builtin_ti_native:
    return nativeShape(Op, Out);
  case Builtin::BI__builtin_ti_native_type:
    return nativeTypeShape(Op, Out);
  // Modules (MetaModules.cpp).
  case Builtin::BI__builtin_ti_module:
    return moduleShape(Op, Out);
  case Builtin::BI__builtin_ti_module_query:
    return moduleQueryShape(Op, Out);
  case Builtin::BI__builtin_ti_preprocessor:
    return preprocessorShape(Op, Out);
  case Builtin::BI__builtin_ti_preprocessor_query:
    if (Op == 0)
      Out.assign({S::Info}); // (d)
    else if (Op == 1)
      Out.assign({S::Info, S::Any, S::Integer}); // (d, s, n)
    else
      return false;
    return true;
  case Builtin::BI__builtin_ti_preprocessor_text:
    if (Op != 0 && Op != 1)
      return false;
    Out.assign({S::Info, S::Integer}); // (d, i)
    return true;
  // Macro calls (MetaTokens.cpp).
  case Builtin::BI__builtin_ti_macro_query:
    if (Op != 0)
      return false;
    Out.clear();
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

/// The name of what an argument of \p Shape must be, for a diagnostic.
static StringRef shapeName(ArgShape Shape) {
  return Shape == ArgShape::Integer ? "an integer"
         : Shape == ArgShape::Info  ? "a std::meta::info"
                                    : "a token sequence";
}

/// Converts argument \p I of \p TheCall as an argument of \p Shape is
/// passed; false if that fails. A token_sequence or token object is passed
/// by value: the evaluation reads its first member, and cannot read through
/// a glvalue.
static bool convertShapedArg(Sema &S, CallExpr *TheCall, unsigned I,
                             ArgShape Shape) {
  ExprResult Arg = S.DefaultFunctionArrayLvalueConversion(TheCall->getArg(I));
  if (Arg.isInvalid())
    return false;
  TheCall->setArg(I, Arg.get());
  QualType T = Arg.get()->getType();
  if (Shape != ArgShape::Sequence || !T->isRecordType() ||
      !Arg.get()->isGLValue())
    return true;
  Arg = S.PerformCopyInitialization(
      InitializedEntity::InitializeTemporary(T.getUnqualifiedType()),
      Arg.get()->getExprLoc(), Arg.get());
  if (Arg.isInvalid())
    return false;
  TheCall->setArg(I, Arg.get());
  return true;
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
    return Error(TheCall->getExprLoc(), "operation " + Twine(Op) + " takes " +
                                            (Variadic ? "at least " : "") +
                                            Twine(NumFixed) + " argument" +
                                            (NumFixed == 1 ? "" : "s") +
                                            " after the operation");

  for (unsigned I = 1, E = TheCall->getNumArgs(); I != E; ++I) {
    ArgShape Shape = Shapes[std::min<size_t>(I - 1, Shapes.size() - 1)];
    if (!convertShapedArg(S, TheCall, I, Shape))
      return true;
    const Expr *Arg = TheCall->getArg(I);
    QualType T = Arg->getType();
    if (!hasShape(T, Shape))
      return Error(Arg->getExprLoc(), "argument " + Twine(I + 1) +
                                          " of type '" + T.getAsString() +
                                          "' is not " + shapeName(Shape));
  }
  return false;
}

//===----------------------------------------------------------------------===//
// Token reflections: the Sema services (MetaSema)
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

bool MetaSemaImpl::substituteIntoSpecialization(
    QualType T, const CXXRecordDecl *Spec, bool Expand, SourceLocation Loc,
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
